#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>

#include "drewTaskMgr.hpp"

class QTableWidget;
class QComboBox;
class QTimer;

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

private:
    void populateTaskTable();

    taskManager manager;
    QTableWidget *taskTable = nullptr;
    QComboBox *sortField = nullptr;
    QComboBox *sortOrder = nullptr;
    QTimer *taskTimer = nullptr;
};



#endif // MAINWINDOW_H
