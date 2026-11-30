#include "mainwindow.h"

#include <QPushButton>
#include <QTableWidget>
#include <QTest>
#include <QTimer>

class MainWindowTest : public QObject
{
    Q_OBJECT

private slots:
    void createsTaskTable()
    {
        MainWindow window;
        const auto *table = window.findChild<QTableWidget *>();

        QVERIFY(table != nullptr);
        QCOMPARE(table->columnCount(), 6);
        QVERIFY(table->rowCount() > 0);
    }

    void refreshButtonUpdatesTaskTable()
    {
        MainWindow window;
        const auto *table = window.findChild<QTableWidget *>();
        const auto buttons = window.findChildren<QPushButton *>();

        QVERIFY(table != nullptr);
        QCOMPARE(buttons.size(), 2);

        QPushButton *refreshButton = nullptr;
        for (QPushButton *button : buttons) {
            if (button->text() == QObject::tr("Refresh")) {
                refreshButton = button;
                break;
            }
        }

        QVERIFY(refreshButton != nullptr);
        QTest::mouseClick(refreshButton, Qt::LeftButton);
        QVERIFY(table->rowCount() > 0);
    }

    void configuresPeriodicRefresh()
    {
        MainWindow window;
        const auto timers = window.findChildren<QTimer *>();

        QCOMPARE(timers.size(), 1);
        QVERIFY(timers.front()->isActive());
        QCOMPARE(timers.front()->interval(), 5000);
    }
};

QTEST_MAIN(MainWindowTest)
#include "test_mainwindow.moc"
