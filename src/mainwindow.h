#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>

#include "drewTaskMgr.hpp"

class QTableWidget;
class QComboBox;
class QLineEdit;
class QTimer;
class QStackedWidget; 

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

    taskManager manager;
    QTableWidget *taskTable = nullptr;
    QComboBox *sortField = nullptr;
    QComboBox *sortOrder = nullptr;
    QTimer *taskTimer = nullptr;
    QLineEdit *searchInput = nullptr; 


};



#endif // MAINWINDOW_H
