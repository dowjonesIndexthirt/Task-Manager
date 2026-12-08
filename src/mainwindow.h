#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>

#include "drewTaskMgr.hpp"
#include "sysInfo.hpp"

#include <unordered_map>

class QTableWidget;
class QComboBox;
class QLineEdit;
class QTimer;
class QStackedWidget; 
class QLabel;
class QProgressBar;
class QTableWidget;
class ResourcePieChart;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

private slots:
    void showSelectedTaskInfo();
    void refreshTaskInfo();
    void sortTasks();
    void searchTasks();

private:
    QStackedWidget *pages = nullptr; 
    void populateTaskTable();
    void populateOpenedApplications();
    QWidget *createSystemDashboard();
    void updateSystemDashboard();
    void updateResourceCharts();
    void applyCurrentSort();

    taskManager manager;
    QTableWidget *taskTable = nullptr;
    QTableWidget *openedApplicationsTable = nullptr;
    QTableWidget *searchResultsTable = nullptr;
    QComboBox *sortField = nullptr;
    QComboBox *sortOrder = nullptr;
    QTimer *taskTimer = nullptr;
    QLineEdit *searchInput = nullptr;

    QLabel *cpuLabel = nullptr;
    QLabel *memoryLabel = nullptr;

    QProgressBar *cpuBar = nullptr;
    QProgressBar *memoryBar = nullptr;

    ResourcePieChart *cpuPieChart = nullptr;
    ResourcePieChart *memoryPieChart = nullptr;

    systemInfo previousSystemInfo;
    bool hasPreviousSystemInfo = false;
    std::unordered_map<pid_t, std::uint64_t> previousProcessCpuTicks;


};



#endif // MAINWINDOW_H
