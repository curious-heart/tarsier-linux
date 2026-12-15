#ifndef MYCONTROLLER_H
#define MYCONTROLLER_H

#include <QObject>
#include <QSet>
#include <QModbusDevice>
#include <QModbusDataUnit>

QT_BEGIN_NAMESPACE
class QModbusClient;
class QModbusReply;
QT_END_NAMESPACE

enum Enm_Connect_State
{
    Connected = 0,
    Connecting = 1,
    Disconnected = 2,
    Disconnecting = 3,
    ConnectError = 4,
};

/**
 * @brief DR 下位机的 Modbus RTU/TCP 传输层。寄存器含义见 dr/dr_registers.h。
 *
 * 在对象所属线程调用。先连接信号并登记业务请求编号，Qt 可能在调用返回前
 * 就报告状态或完成请求。连接失效后上层应废弃在途编号，旧会话的回复会被丢弃。
 * requestId 由上层分配，只在本进程关联回复，不写入 Modbus 报文。
 */
class MyController : public QObject
{
    Q_OBJECT
public:
    explicit MyController(QObject *parent = nullptr);
    ~MyController();

    /**
     * @brief 从 SettingCfg 读取连接参数。NIC 选择 TCP，其余接口按串口处理。
     * @return 0 已发起连接，1 配置无效或会话尚未释放，2 Qt 拒绝连接请求。
     * 上层以 modbusStateChanged(Connected) 为准，再启动设备同步。
     */
    int ConnectionController();

    /** 请求关闭，固定返回 0。已有会话发出 Disconnected 后才可重连。 */
    int DisconnectionController();

    /**
     * @brief 从零基地址 address 连读 size 个保持寄存器，serverAddress 为站号 1～247。
     * @param requestId 普通后台读用 0，需单独核对的读请求使用非零编号。
     * 同一起始地址已有读请求时，忽略重复后台读，带编号的新请求立即返回空表。
     */
    void readData(int address, quint16 size, int serverAddress, quint64 requestId = 0);

    /**
     * @brief 单个保持寄存器写入。address 为零基地址，站号 1～247，size 和数据项数均为 1。
     * @return false 表示提交失败，无需等待完成信号。true 表示已取得 Qt 回复对象，
     *         仍须核对 writeDataFinished 的编号、地址和结果。写请求不自动重发。
     */
    bool writeData(int address, quint16 size, int serverAddress, QVector<quint16> data, quint64 requestId = 0);
private:
    QModbusClient *modbusDevice = nullptr;
    QSet<int> pendingReads;
    bool closing = false;
    bool deliveringReply = false;
    quint64 generation = 0;
    void retireClient();
    void closeSession(bool insideBackend);
    void watchReply(QModbusReply *reply);

signals:
    /**
     * @brief modbusErrorOccurred 下位机操作中出现错误
     * @param errorInfo 错误信息
     */
    void modbusErrorOccurred(QString errorInfo);
    /**
     * @brief modbusStateChanged modbus状态已经改变
     * @param state 状态码, enum Enm_Connect_State
     */
    void modbusStateChanged(int state);
    /**
     * @brief 以寄存器地址为键返回连续读数，requestId 原样传回。
     * 空表表示带编号的请求失败。后台读只报告成功结果，错误和断开另有信号。
     */
    void readDataFinished(QMap<int,quint16> map, quint64 requestId);
    /**
     * @brief cmd_addr 和 requestId 来自原请求。ret 为 true 表示功能码、地址和值回显匹配。
     * 设备的实际输出和操作状态仍需通过相应读数判断。
     */
    void writeDataFinished(int cmd_addr, bool ret, quint64 requestId);

private slots:
    void onModbusErrorOccurred(QModbusDevice::Error newError);
    void onModbusStateChanged(QModbusDevice::State);
};


#endif // MYCONTROLLER_H
