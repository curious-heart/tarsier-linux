#include "mycontroller.h"
#include "settingcfg.h"
#include <QModbusRtuSerialMaster>
#include <QModbusTcpClient>
#include <QTcpSocket>
#include <QScopedValueRollback>
#include <QTimer>
#include <QSerialPort>

MyController::MyController(QObject *parent) : QObject(parent) {}

MyController::~MyController()
{
    retireClient();
}

void MyController::retireClient()
{
    ++generation;
    pendingReads.clear();
    auto *client = modbusDevice;
    modbusDevice = nullptr;
    if (!client)
        return;
    client->disconnect(this);
    // TCP 不等待发送缓冲刷出。RTU close 会中止队列内所有尚未完成的请求。
    if (auto *socket = qobject_cast<QTcpSocket *>(client->device()))
        socket->abort();
    client->disconnectDevice();
    client->deleteLater();
}

int MyController::ConnectionController()
{
    const auto &cfg = SettingCfg::getInstance().getSystemSettingCfg();
    if (closing || modbusDevice || !cfg.communicationValid())
        return 1;
    const auto session = ++generation;
    if (cfg.hvCtrlIntfName == gs_hvCtrlIntfName_NIC)
    {
        modbusDevice = new QModbusTcpClient(this);
        modbusDevice->setConnectionParameter(QModbusDevice::NetworkAddressParameter, cfg.mb_tcp_ip_addr);
        modbusDevice->setConnectionParameter(QModbusDevice::NetworkPortParameter, cfg.mb_tcp_port);
    }
    else
    {
        modbusDevice = new QModbusRtuSerialMaster(this);
        modbusDevice->setConnectionParameter(QModbusDevice::SerialPortNameParameter, cfg.hvCtrlIntfName);
        modbusDevice->setConnectionParameter(QModbusDevice::SerialParityParameter, cfg.serialParity);
        modbusDevice->setConnectionParameter(QModbusDevice::SerialBaudRateParameter, cfg.serialBaudRate);
        modbusDevice->setConnectionParameter(QModbusDevice::SerialDataBitsParameter, cfg.serialDataBits);
        modbusDevice->setConnectionParameter(QModbusDevice::SerialStopBitsParameter, cfg.serialStopBits);
    }
    modbusDevice->setTimeout(cfg.timeout);
    // Qt 将重试次数复制到每个请求。默认禁止重发，尤其是操作类写入。
    modbusDevice->setNumberOfRetries(0);
    connect(modbusDevice, &QModbusClient::errorOccurred, this, &MyController::onModbusErrorOccurred);
    connect(modbusDevice, &QModbusClient::stateChanged, this, &MyController::onModbusStateChanged);
    // 连接期限独立于单次 Modbus 请求超时，随本次客户端一起释放。
    auto *deadline = new QTimer(modbusDevice);
    deadline->setObjectName("connectionDeadline");
    deadline->setSingleShot(true);
    connect(deadline, &QTimer::timeout, this, [this, session] {
        if (session == generation && modbusDevice && modbusDevice->state() == QModbusDevice::ConnectingState)
        {
            emit modbusErrorOccurred(tr("下位机连接超时"));
            DisconnectionController();
        }
    });
    connect(modbusDevice, &QModbusClient::stateChanged, deadline, [deadline](QModbusDevice::State state) {
        if (state != QModbusDevice::ConnectingState)
            deadline->stop();
    });
    deadline->start(30000);
    return modbusDevice->connectDevice() ? 0 : 2;
}

int MyController::DisconnectionController()
{
    closeSession(deliveringReply);
    return 0;
}

void MyController::closeSession(bool insideBackend)
{
    if (!modbusDevice || closing)
        return;
    // 显式取消（含主窗口超时）立即清队列。底层自身的错误通知须先离开 Qt 回调栈。
    closing = true;
    ++generation;
    if (!insideBackend)
        retireClient();
    emit modbusStateChanged(Disconnecting);
    QTimer::singleShot(0, this, [this] {
        if (modbusDevice)
            retireClient();
        closing = false;
        emit modbusStateChanged(Disconnected);
    });
}

void MyController::watchReply(QModbusReply *reply)
{
    // 覆盖串口无法完成写入、TCP 只收到部分报文等底层响应计时器未运行的情况。
    const auto session = generation;
    QTimer::singleShot(30000, reply, [this, session, reply] {
        if (generation == session && !reply->isFinished())
        {
            emit modbusErrorOccurred(tr("下位机请求超时"));
            DisconnectionController();
        }
    });
}

void MyController::readData(int address, quint16 size, int serverAddress, quint64 requestId)
{
    if (pendingReads.contains(address) && !requestId)
        return;
    const auto session = generation;
    QModbusReply *reply = nullptr;
    if (!closing && modbusDevice && modbusDevice->state() == QModbusDevice::ConnectedState
            && serverAddress >= 1 && serverAddress <= 247 && !pendingReads.contains(address))
    {
        // 只有带事务编号的 TCP 后台读允许配置重试。RTU 超时后必须隔离会话。
        auto *client = modbusDevice;
        if (!requestId && qobject_cast<QModbusTcpClient *>(client))
            client->setNumberOfRetries(SettingCfg::getInstance().getSystemSettingCfg().numberOfRetries);
        const QModbusDataUnit unit(QModbusDataUnit::HoldingRegisters, address, size);
        reply = client->sendReadRequest(unit, serverAddress);
        client->setNumberOfRetries(0);
    }
    if (!reply)
    {
        if (session == generation && modbusDevice && !pendingReads.contains(address))
            closeSession(true);
        if (requestId)
            emit readDataFinished({}, requestId);
        return;
    }
    pendingReads.insert(address);
    auto finish = [this, reply, session, requestId, address, size] {
        // Qt 5 TCP 断开时可能再次完成尚未析构的 reply。
        reply->disconnect(this);
        reply->deleteLater();
        QScopedValueRollback<bool> guard(deliveringReply, true);
        if (session != generation)
            return;
        pendingReads.remove(address);
        QMap<int, quint16> values;
        const auto unit = reply->result();
        if (reply->error() == QModbusDevice::NoError
                && reply->rawResult().functionCode() == QModbusPdu::ReadHoldingRegisters
                && unit.registerType() == QModbusDataUnit::HoldingRegisters
                && unit.startAddress() == address && unit.valueCount() == size)
        {
            for (int i = 0; i < size; ++i)
                values.insert(address + i, unit.value(i));
        }
        else
        {
            emit modbusErrorOccurred(tr("下位机读取失败或回复不匹配：%1").arg(reply->errorString()));
            closeSession(true);
        }
        if (requestId || !values.isEmpty())
            emit readDataFinished(values, requestId);
    };
    watchReply(reply);
    if (reply->isFinished())
        finish();
    else
        connect(reply, &QModbusReply::finished, this, finish);
}

bool MyController::writeData(int address, quint16 size, int serverAddress, QVector<quint16> data,
                             quint64 requestId)
{
    // 工程中所有写入均为单寄存器写，必须收到地址和值完全一致的回显。
    if (closing || !modbusDevice || modbusDevice->state() != QModbusDevice::ConnectedState
            || serverAddress < 1 || serverAddress > 247 || size != 1 || data.size() != 1)
        return false;
    const auto session = generation;
    const QModbusDataUnit unit(QModbusDataUnit::HoldingRegisters, address, data);
    modbusDevice->setNumberOfRetries(0);
    auto *reply = modbusDevice->sendWriteRequest(unit, serverAddress);
    if (!reply)
        return false;
    auto finish = [this, reply, address, session, requestId, data] {
        // Qt 5 TCP 断开时可能再次完成尚未析构的 reply。
        reply->disconnect(this);
        reply->deleteLater();
        QScopedValueRollback<bool> guard(deliveringReply, true);
        if (session != generation)
            return;
        const auto result = reply->result();
        const bool ok = reply->error() == QModbusDevice::NoError
                && reply->rawResult().functionCode() == QModbusPdu::WriteSingleRegister
                && result.registerType() == QModbusDataUnit::HoldingRegisters
                && result.startAddress() == address && result.values() == data;
        if (!ok)
        {
            emit modbusErrorOccurred(tr("下位机写入失败或回显不匹配：%1").arg(reply->errorString()));
            closeSession(true);
        }
        emit writeDataFinished(address, ok, requestId);
    };
    watchReply(reply);
    if (reply->isFinished())
        finish();
    else
        connect(reply, &QModbusReply::finished, this, finish);
    return true;
}

void MyController::onModbusErrorOccurred(QModbusDevice::Error error)
{
    if (sender() != modbusDevice || closing || error == QModbusDevice::NoError)
        return;
    QString message = modbusDevice->errorString();
    if (auto *port = qobject_cast<QSerialPort *>(modbusDevice->device()))
    {
        QString reason;
        if (modbusDevice->state() == QModbusDevice::ConnectedState)
            reason = tr("连接中断");
        else if (port->error() == QSerialPort::DeviceNotFoundError)
            reason = tr("设备不存在");
        else if (port->error() == QSerialPort::PermissionError || port->error() == QSerialPort::OpenError)
            reason = tr("打开失败，可能权限不足或端口被占用");
        else
            reason = tr("打开失败");
        message = tr("串口 %1 %2（%3）").arg(modbusDevice->connectionParameter(
                    QModbusDevice::SerialPortNameParameter).toString(), reason, message);
    }
    emit modbusErrorOccurred(message);
    closeSession(true);
}

void MyController::onModbusStateChanged(QModbusDevice::State state)
{
    if (sender() != modbusDevice || closing)
        return;
    if (state == QModbusDevice::ConnectedState)
        emit modbusStateChanged(Connected);
    else if (state == QModbusDevice::ConnectingState)
        emit modbusStateChanged(Connecting);
    else
    {
        // Qt 可能先通知断开，再发出 Modbus 错误。主动关闭已由 closing 隔离。
        if (auto *socket = qobject_cast<QTcpSocket *>(modbusDevice->device()))
        {
            const QString detail = socket->error() == QAbstractSocket::UnknownSocketError
                    ? tr("连接已断开") : socket->errorString();
            emit modbusErrorOccurred(tr("TCP 连接失败或中断（%1）").arg(detail));
        }
        closeSession(true);
    }
}
