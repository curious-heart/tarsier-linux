#include <QtTest>
#include "dr_parameters.h"
#include "dr_registers.h"

class DrParametersTest : public QObject
{
    Q_OBJECT
private slots:
    void addresses()
    {
        const QList<int> actual = {
            HSV, OTA, BaudRate, ServerAddress, State, VoltSet, FilamentSet,
            ExposureTime, Voltmeter, Ammeter, RangeIndicationStatus, ExposureStatus,
            RangeIndicationStart, ExposureStart, BatteryLevel, BatteryVoltmeter,
            OilBoxTemperature, Fixpos, Fixval, Workstatus, exposureCount
        };
        const QList<int> expected = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 18, 19, 20, 21};
        QCOMPARE(actual, expected);
    }

    void durations_data()
    {
        QTest::addColumn<int>("index");
        for (int i = 0; i < 17; ++i)
            QTest::newRow(qPrintable(QString::number(i))) << i;
    }

    void durations()
    {
        QFETCH(int, index);
        const DrParameters params{70, 3000, index};
        const quint16 ms = 500 + 50 * index;
        QMap<int, quint16> values{{5, 70}, {6, 3000}, {7, ms}};
        QCOMPARE(DrParameters::seconds[index], ms / 1000.0f);
        QCOMPARE(params.registerValues(), values);
        for (int delta = -6; delta <= 5; ++delta)
        {
            values[7] = ms + delta;
            QCOMPARE(DrParameters::monitoringIndex(values[7]), delta >= -5 && delta <= 4 ? index : -1);
            QCOMPARE(params.matchesRecovery(values), delta == 0);
        }
        values[7] = ms;
        values[6]++;
        QVERIFY(!params.matchesRecovery(values));
        values.remove(6);
        QVERIFY(!params.matchesRecovery(values));
    }

    void boundaries()
    {
        const DrParameters low{55, 500, 0}, high{90, 8000, 16};
        QVERIFY(low.valid() && high.valid());
        const DrParameters invalid[] = {
            {54, 500, 0}, {91, 500, 0}, {70, 499, 0}, {70, 8001, 0},
            {70, 3000, -1}, {70, 3000, 17}
        };
        for (const auto &params : invalid)
        {
            QVERIFY(!params.valid());
            QVERIFY(params.registerValues().isEmpty());
            QVERIFY(!params.matchesRecovery({}));
        }
        QCOMPARE(DrParameters::monitoringIndex(65535), -1);
    }
};

QTEST_APPLESS_MAIN(DrParametersTest)
#include "tst_drparameters.moc"
