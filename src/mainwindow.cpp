#include "mainwindow.h"

#include <QAbstractItemView>
#include <QComboBox>
#include <QDialog>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QProgressBar>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QMessageBox>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>
#include <QTimer>
#include <QStackedWidget>
#include <QLineEdit>
#include <QDebug>
#include <QPainter>
#include <QPaintEvent>
#include <QTabWidget>
#include <QMouseEvent>

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <unistd.h>

struct PieSlice
{
    QString label;
    QString details;
    double value = 0.0;
    QColor color;
};

class ResourcePieChart : public QWidget
{
public:
    explicit ResourcePieChart(QWidget *parent = nullptr) : QWidget(parent)
    {
        setMinimumSize(240, 150);
    }

    void setData(const QString &title, std::vector<PieSlice> slices)
    {
        chartTitle = title;
        chartSlices = std::move(slices);
        update();
    }

protected:
    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() != Qt::LeftButton || chartSlices.empty())
            return;

        const int diameter = std::min(height() - 35, width() / 2 - 12);
        const QRect pieRect(8, 29, diameter, diameter);
        if (!pieRect.contains(event->pos()))
            return;

        double total = 0.0;
        for (const PieSlice &slice : chartSlices)
            total += std::max(0.0, slice.value);
        if (total <= 0.0)
            return;

        constexpr double pi = 3.14159265358979323846;
        const QPointF center = pieRect.center();
        const QPointF point = event->pos();
        const double angle = std::atan2(-(point.y() - center.y()),
                                        point.x() - center.x()) * 180.0 / pi;
        const double clockwiseFromTop = std::fmod(90.0 - angle + 360.0, 360.0);

        double boundary = 0.0;
        for (const PieSlice &slice : chartSlices) {
            boundary += std::max(0.0, slice.value) / total * 360.0;
            if (clockwiseFromTop <= boundary) {
                QMessageBox detailsBox(QMessageBox::Information,
                                       QString(),
                                       QStringLiteral("%1\nShare: %2%")
                                           .arg(slice.details)
                                           .arg(100.0 * slice.value / total, 0, 'f', 1),
                                       QMessageBox::Ok,
                                       this);
                // Keep long process names and chart headings from being
                // squeezed or clipped in the automatically-sized dialog.
                detailsBox.setMinimumWidth(460);
                detailsBox.setMinimumHeight(180);
                detailsBox.exec();
                return;
            }
        }
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::white);
        painter.drawText(QRect(0, 4, width(), 20), Qt::AlignCenter, chartTitle);

        double total = 0.0;
        for (const PieSlice &slice : chartSlices)
            total += std::max(0.0, slice.value);

        const int diameter = std::min(height() - 35, width() / 2 - 12);
        const QRect pieRect(8, 29, diameter, diameter);
        int previousBoundary = 0;
        const int legendX = diameter + 20;
        int legendY = 32;

        if (total <= 0.0) {
            painter.setBrush(QColor("#444444"));
            painter.drawEllipse(pieRect);
            painter.drawText(QRect(legendX, legendY, width() - legendX - 4, 20),
                             Qt::AlignLeft, tr("Waiting for data"));
            return;
        }

        QFontMetrics metrics(painter.font());
        for (std::size_t index = 0; index < chartSlices.size(); ++index) {
            const PieSlice &slice = chartSlices[index];
            if (slice.value <= 0.0)
                continue;

            double cumulativeValue = 0.0;
            for (std::size_t previous = 0; previous <= index; ++previous)
                cumulativeValue += std::max(0.0, chartSlices[previous].value);

            const int nextBoundary = static_cast<int>(std::lround(
                cumulativeValue / total * 360.0 * 16.0));
            const int spanAngle = previousBoundary - nextBoundary;
            painter.setBrush(slice.color);
            painter.drawPie(pieRect, 90 * 16 - previousBoundary, spanAngle);
            previousBoundary = nextBoundary;

            painter.setBrush(slice.color);
            painter.drawRect(legendX, legendY + 3, 10, 10);
            painter.setPen(Qt::white);
            const QString text = slice.label;
            painter.drawText(QRect(legendX + 15, legendY,
                                   width() - legendX - 18, metrics.height()),
                             Qt::AlignLeft | Qt::TextSingleLine, text);
            legendY += metrics.height() + 3;
            if (legendY > height() - metrics.height())
                break;
        }
    }

private:
    QString chartTitle;
    std::vector<PieSlice> chartSlices;
};

namespace {
QString processStateDescription(char state)
{
    switch (state) {
    case 'R':
        return QObject::tr("R - Running or ready to run. The process is currently using the CPU or waiting for CPU time.");
    case 'S':
        return QObject::tr("S - Interruptible sleep. The process is waiting for an event, input, or another resource.");
    case 'D':
        return QObject::tr("D - Uninterruptible sleep. The process is waiting for a system resource, usually disk or hardware activity.");
    case 'T':
        return QObject::tr("T - Stopped or being traced. The process has been paused, often by a debugger or a stop command.");
    case 'Z':
        return QObject::tr("Z - Zombie. The process has finished, but its parent process has not collected its exit information yet.");
    case 'I':
        return QObject::tr("I - Idle kernel thread. This is a kernel thread that is currently idle.");
    case 'X':
        return QObject::tr("X - Dead. The process has finished and is no longer active.");
    default:
        return QObject::tr("Unknown process state.");
    }
}

bool isApplicationLauncher(const std::string &name)
{
    // These processes commonly launch applications but are not applications
    // themselves. An application launched from one of them should remain in
    // the list as a top-level application.
    static const std::unordered_set<std::string> launchers = {
        "bash", "dash", "fish", "sh", "zsh",
        "systemd", "systemd --user", "gnome-shell", "plasmashell",
        "xfce4-session", "mate-session", "cinnamon", "sway",
        "wayfire", "lxsession", "startplasma-x11", "startplasma-wayland",
        "xfce4-panel", "nautilus", "dolphin", "thunar",
        "gnome-terminal-server", "konsole", "xterm"
    };
    return launchers.find(name) != launchers.end();
}

bool isBackgroundService(const std::string &name)
{
    static const std::unordered_set<std::string> services = {
        "systemd", "sd-pam", "systemd-logind", "systemd-resolved", "systemd-timesyncd",
        "dbus-daemon", "dbus-broker", "at-spi-bus-launcher", "at-spi2-registryd",
        "dconf-service", "gpg-agent", "ssh-agent", "pipewire", "pipewire-pulse",
        "pulseaudio", "wireplumber", "ibus-daemon", "fcitx5", "gvfsd",
        "gvfsd-fuse", "gvfs-udisks2-volume-monitor", "tracker-miner-fs-3",
        "tracker-extract-3"
    };

    if (services.find(name) != services.end())
        return true;

    // These helpers commonly have a suffix identifying a specific desktop
    // session, but are still background services rather than opened apps.
    return name.rfind("systemd-", 0) == 0 ||
           name.rfind("gnome-", 0) == 0 ||
           name.rfind("gsd-", 0) == 0 ||
           name.rfind("gvfsd-", 0) == 0 ||
           name.rfind("xdg-document-portal", 0) == 0 ||
           name.rfind("xdg-permission-store", 0) == 0;
}

bool isApplicationSubprocess(const task &process,
                             const std::unordered_map<pid_t, const task *> &byPid,
                             uid_t currentUser)
{
    const auto parent = byPid.find(process.parentPiD);
    if (parent == byPid.end() || parent->second->uid != currentUser)
        return false;

    return !isApplicationLauncher(parent->second->name);
}
}

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent)
{
    setWindowTitle(tr("Task Manager"));
    taskTimer = new QTimer(this);

    connect(taskTimer, &QTimer::timeout, this, &MainWindow::refreshTaskInfo);

    taskTimer->start(5000);

    auto *container = new QWidget(this);
    auto *layout = new QVBoxLayout(container);

    auto *viewLayout = new QHBoxLayout;
    auto *buttonLayout = new QHBoxLayout;

    auto *showButton = new QPushButton(tr("Show selected task"), container);
    auto *view1 = new QPushButton(tr("All Processes"), container);
    auto *view2 = new QPushButton(tr("Search"), container);
    auto *view3 = new QPushButton(tr("Opened Applications"), container);

    sortField = new QComboBox(container);
    sortField->addItem(tr("PID"));
    sortField->addItem(tr("User ID"));
    sortField->addItem(tr("Name"));
    sortField->addItem(tr("User CPU ticks"));
    sortField->addItem(tr("System CPU ticks"));
    sortField->addItem(tr("RAM (KB)"));
    sortField->addItem(tr("Virtual memory (KB)"));

    sortOrder = new QComboBox(container);
    sortOrder->addItem(tr("Ascending"));
    sortOrder->addItem(tr("Descending"));

    auto *sortButton = new QToolButton(container);
    sortButton->setText(tr("Sort"));

    taskTable = new QTableWidget(container);
    taskTable->setColumnCount(6);
    taskTable->setHorizontalHeaderLabels({
        tr("PID"), tr("Name"), tr("State"), tr("RAM (KB)"),
        tr("Virtual (KB)"), tr("Threads")
    });
    taskTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    taskTable->setSelectionMode(QAbstractItemView::SingleSelection);
    taskTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    taskTable->horizontalHeader()->setStretchLastSection(true);
    taskTable->setSortingEnabled(false);

    // Explain each column when the user hovers over its heading.
    taskTable->horizontalHeaderItem(0)->setToolTip(
        tr("PID: the unique process ID assigned to this running program."));
    taskTable->horizontalHeaderItem(1)->setToolTip(
        tr("Name: the name of the program or process."));
    taskTable->horizontalHeaderItem(2)->setToolTip(
        tr("State: the current condition of the process. R = running, S = interruptible sleep, D = uninterruptible sleep, T = stopped, Z = zombie, and I = idle kernel thread. Hover over a state value for its full description."));
    taskTable->horizontalHeaderItem(3)->setToolTip(
        tr("RAM: the amount of physical memory currently used by the process. High values can affect system performance."));
    taskTable->horizontalHeaderItem(4)->setToolTip(
        tr("Virtual memory: the total virtual address space reserved by the process. This is not always physical RAM."));
    taskTable->horizontalHeaderItem(5)->setToolTip(
        tr("Threads: smaller units of work inside a process. More threads can allow more work at once, but also use more resources."));

    // Top page-selection buttons
    viewLayout->addWidget(view3);
    viewLayout->addWidget(view1);
    viewLayout->addWidget(view2);

    // Controls used by the Opened Applications page.
    buttonLayout->addWidget(showButton);
    buttonLayout->addWidget(sortField);
    buttonLayout->addWidget(sortOrder);
    buttonLayout->addWidget(sortButton);

    // Create the stacked pages
    pages = new QStackedWidget(container);

    // All Processes page
    auto *allProcPage = new QWidget;
    auto *allProcLayout = new QVBoxLayout(allProcPage);

    allProcLayout->addWidget(taskTable);



    // Search page
    auto *searchPage = new QWidget;
    auto *searchLayout = new QVBoxLayout(searchPage);

    auto *searchLabel = new QLabel(tr("Search Process"), searchPage );
    searchInput = new QLineEdit(searchPage);
    auto *searchButton = new QPushButton(tr("search")); 

    searchInput->setPlaceholderText(tr("Enter a process name or PID"));

    searchResultsTable = new QTableWidget(searchPage);
    searchResultsTable->setColumnCount(6);
    searchResultsTable->setHorizontalHeaderLabels({
        tr("PID"), tr("Name"), tr("State"), tr("RAM (KB)"),
        tr("Virtual (KB)"), tr("Threads")
    });
    searchResultsTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    searchResultsTable->setSelectionMode(QAbstractItemView::SingleSelection);
    searchResultsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    searchResultsTable->horizontalHeader()->setStretchLastSection(true);
    searchResultsTable->setSortingEnabled(false);

    searchLayout->addWidget(searchLabel);
    searchLayout->addWidget(searchInput);
    searchLayout->addWidget(searchButton);
    searchLayout->addWidget(searchResultsTable);

    // Opened Applications page. Processes owned by the logged-in user are
    // shown here so this view is distinct from the complete process list.
    auto *openedApplicationsPage = new QWidget;
    auto *openedApplicationsLayout = new QVBoxLayout(openedApplicationsPage);
    auto *openedApplicationsLabel = new QLabel(
        tr("Applications currently opened by the logged-in user"),
        openedApplicationsPage);
    openedApplicationsLabel->setWordWrap(true);

    openedApplicationsTable = new QTableWidget(openedApplicationsPage);
    openedApplicationsTable->setColumnCount(5);
    openedApplicationsTable->setHorizontalHeaderLabels({
        tr("Application"), tr("PID"), tr("Command"), tr("State"),
        tr("RAM (KB)")
    });
    openedApplicationsTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    openedApplicationsTable->setSelectionMode(QAbstractItemView::SingleSelection);
    openedApplicationsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    openedApplicationsTable->horizontalHeader()->setStretchLastSection(true);
    openedApplicationsTable->setSortingEnabled(false);
    openedApplicationsTable->horizontalHeaderItem(0)->setToolTip(
        tr("The name of an application process owned by the logged-in user."));
    openedApplicationsTable->horizontalHeaderItem(2)->setToolTip(
        tr("The command used to open the application."));

    openedApplicationsLayout->addWidget(openedApplicationsLabel);
    openedApplicationsLayout->addLayout(buttonLayout);
    openedApplicationsLayout->addWidget(openedApplicationsTable);

    // Add pages to the stack
    pages->addWidget(allProcPage);
    pages->addWidget(searchPage);
    pages->addWidget(openedApplicationsPage);

    // Main window layout
    layout->addLayout(viewLayout);

    auto *contentLayout = new QHBoxLayout;
    contentLayout->addWidget(pages, 3);
    contentLayout->addWidget(createSystemDashboard(), 1);
    layout->addLayout(contentLayout);

    setCentralWidget(container);

    connect(view1, &QPushButton::clicked, this, [this](){
            pages->setCurrentIndex(0);
    });
    connect(view2, &QPushButton::clicked, this, [this]{
        pages->setCurrentIndex(1);
    });
    connect(view3, &QPushButton::clicked, this, [this]{
        pages->setCurrentIndex(2);
    });
    connect(showButton, &QPushButton::clicked,
            this, &MainWindow::showSelectedTaskInfo
    );
    connect(sortButton, &QPushButton::clicked,
            this, &MainWindow::sortTasks
    );
    connect(taskTable, &QTableWidget::cellDoubleClicked,
            this, [this](int, int) { showSelectedTaskInfo();
    });
    connect(openedApplicationsTable, &QTableWidget::cellDoubleClicked,
            this, [this](int, int) { showSelectedTaskInfo();
    });
    connect(searchButton, &QPushButton::clicked,
            this, &MainWindow::searchTasks);
    connect(searchInput, &QLineEdit::returnPressed,
            this, &MainWindow::searchTasks);

    resize(850, 520);
    pages->setCurrentIndex(2);
    refreshTaskInfo();
}

MainWindow::~MainWindow() = default;

void MainWindow::refreshTaskInfo()
{
    manager.refresh();
    applyCurrentSort();
    populateTaskTable();
    populateOpenedApplications();
    updateSystemDashboard();
    updateResourceCharts();
}

void MainWindow::searchTasks()
{
    const QString searchText = searchInput->text().trimmed();
    const std::vector<task> matches = manager.find(searchText.toStdString());
    searchResultsTable->setRowCount(0);

    for (const task &process : matches) {
        const int row = searchResultsTable->rowCount();
        searchResultsTable->insertRow(row);

        searchResultsTable->setItem(row, 0,
                                    new QTableWidgetItem(QString::number(process.pid)));
        searchResultsTable->setItem(
            row, 1, new QTableWidgetItem(QString::fromStdString(process.name)));
        searchResultsTable->setItem(
            row, 2,
            new QTableWidgetItem(QString(QChar::fromLatin1(process.state))));
        searchResultsTable->setItem(
            row, 3,
            new QTableWidgetItem(QString::number(process.residentMemKB)));
        searchResultsTable->setItem(
            row, 4,
            new QTableWidgetItem(QString::number(process.virtMemKB)));
        searchResultsTable->setItem(
            row, 5,
            new QTableWidgetItem(QString::number(process.threadCount)));
    }

    searchResultsTable->resizeColumnsToContents();
}

QWidget *MainWindow::createSystemDashboard()
{
    auto *dashboard = new QWidget(this);
    dashboard->setMinimumWidth(260);

    auto *dashboardLayout = new QVBoxLayout(dashboard);

    auto *summaryBox = new QGroupBox(tr("System Summary"), dashboard);
    auto *summaryLayout = new QGridLayout(summaryBox);

    cpuLabel = new QLabel(tr("Total CPU Usage\n--%"), summaryBox);
    memoryLabel = new QLabel(tr("Memory Used / Available\n-- / --"), summaryBox);

    summaryLayout->addWidget(cpuLabel, 0, 0);
    summaryLayout->addWidget(memoryLabel, 0, 1);

    auto *resourceBox = new QGroupBox(tr("Resource Usage Breakdown"), dashboard);
    auto *resourceLayout = new QVBoxLayout(resourceBox);

    auto *chartTabs = new QTabWidget(resourceBox);
    cpuPieChart = new ResourcePieChart(resourceBox);
    memoryPieChart = new ResourcePieChart(resourceBox);
    chartTabs->addTab(cpuPieChart, tr("CPU"));
    chartTabs->addTab(memoryPieChart, tr("Memory"));
    resourceLayout->addWidget(chartTabs);

    cpuBar = new QProgressBar(resourceBox);
    memoryBar = new QProgressBar(resourceBox);

    cpuBar->setFormat(tr("CPU: %p%"));
    memoryBar->setFormat(tr("Memory: %p%"));

    resourceLayout->addWidget(cpuBar);
    resourceLayout->addWidget(memoryBar);

    dashboardLayout->addWidget(summaryBox);
    dashboardLayout->addWidget(resourceBox);
    dashboardLayout->addStretch();

    return dashboard;
}

void MainWindow::updateResourceCharts()
{
    const auto &tasks = manager.getTasks();
    std::vector<PieSlice> cpuSlices;
    std::vector<PieSlice> memorySlices;

    for (const task &process : tasks) {
        const auto totalTicks = process.userCpuTicks + process.systemCpuTicks;
        const auto previousTicks = previousProcessCpuTicks.find(process.pid);
        const std::uint64_t cpuTicks = previousTicks == previousProcessCpuTicks.end()
                                           ? totalTicks
                                           : (totalTicks >= previousTicks->second
                                                  ? totalTicks - previousTicks->second
                                                  : totalTicks);
        const QColor color = QColor::fromHsv(
            static_cast<int>((static_cast<std::uint64_t>(process.pid) * 47) % 360),
            190, 230);
        const QString label = QString::fromStdString(process.name).isEmpty()
                                  ? QStringLiteral("PID %1").arg(process.pid)
                                  : QString::fromStdString(process.name);

        if (cpuTicks > 0)
            cpuSlices.push_back({label,
                                 tr("Process: %1\nPID: %2\nCPU ticks in interval: %3")
                                     .arg(label).arg(process.pid).arg(cpuTicks),
                                 static_cast<double>(cpuTicks), color});
        if (process.residentMemKB > 0)
            memorySlices.push_back({label,
                                    tr("Process: %1\nPID: %2\nResident memory: %3 KB")
                                        .arg(label).arg(process.pid)
                                        .arg(process.residentMemKB),
                                    static_cast<double>(process.residentMemKB), color});

        previousProcessCpuTicks[process.pid] = totalTicks;
    }

    auto reduceSlices = [](std::vector<PieSlice> slices) {
        constexpr std::size_t maxSlices = 7;
        std::sort(slices.begin(), slices.end(),
                  [](const PieSlice &a, const PieSlice &b) {
                      return a.value > b.value;
                  });
        if (slices.size() > maxSlices) {
            double otherValue = 0.0;
            for (std::size_t i = maxSlices - 1; i < slices.size(); ++i)
                otherValue += slices[i].value;
            slices.resize(maxSlices - 1);
            slices.push_back({QObject::tr("Other processes"),
                              QObject::tr("Combined usage from smaller processes: %1")
                                  .arg(otherValue, 0, 'f', 0),
                              otherValue,
                              QColor("#777777")});
        }
        return slices;
    };

    cpuPieChart->setData(tr("CPU by process"), reduceSlices(std::move(cpuSlices)));
    memoryPieChart->setData(tr("Memory by process"),
                            reduceSlices(std::move(memorySlices)));
}

void MainWindow::updateSystemDashboard()
{
    systemInfo currentSystemInfo;
    if (!collectSysInfo(currentSystemInfo)) {
        return;
    }

    if (hasPreviousSystemInfo) {
        const percentageSystemInfo percentages =
            calcPercentages(previousSystemInfo, currentSystemInfo);

        if (percentages.cpuUsage >= 0.0) {
            const int cpuUsage = static_cast<int>(percentages.cpuUsage);
            cpuLabel->setText(tr("Total CPU Usage\n%1%").arg(cpuUsage));
            cpuBar->setValue(cpuUsage);
        }

        if (percentages.memoryUsage >= 0.0) {
            const int memoryUsage = static_cast<int>(percentages.memoryUsage);
            const auto usedMemoryGB = (currentSystemInfo.totalMemKB -
                                       currentSystemInfo.availableMemKB) /
                                      1024.0 / 1024.0;
            const auto totalMemoryGB = currentSystemInfo.totalMemKB /
                                       1024.0 / 1024.0;

            memoryLabel->setText(
                tr("Memory Used / Available\n%1 GB / %2 GB")
                    .arg(usedMemoryGB, 0, 'f', 1)
                    .arg(totalMemoryGB, 0, 'f', 1));
            memoryBar->setValue(memoryUsage);
        }
    }

    previousSystemInfo = currentSystemInfo;
    hasPreviousSystemInfo = true;
}
void MainWindow::sortTasks()
{
    applyCurrentSort();
    populateTaskTable();
}

void MainWindow::applyCurrentSort()
{
    const bool ascending = sortOrder->currentIndex() == 0;

    switch (sortField->currentIndex()) {
    case 0:
        manager.sortByPID(ascending);
        break;
    case 1:
        manager.sortByUID(ascending);
        break;
    case 2:
        manager.sortByName(ascending);
        break;
    case 3:
        manager.sortByUserCpuTicks(ascending);
        break;
    case 4:
        manager.sortBySystemCpuTicks(ascending);
        break;
    case 5:
        manager.sortByResidentMemKB(ascending);
        break;
    case 6:
        manager.sortByVirtMemKB(ascending);
        break;
    default:
        return;
    }
}

void MainWindow::populateTaskTable()
{
    const auto &tasks = manager.getTasks();
    taskTable->setRowCount(0);
    taskTable->setRowCount(static_cast<int>(tasks.size()));

    for (int row = 0; row < taskTable->rowCount(); ++row) {
        const task &process = tasks[static_cast<std::size_t>(row)];

        auto *pidItem = new QTableWidgetItem(QString::number(process.pid));
        pidItem->setToolTip(tr("PID uniquely identifies this process."));
        taskTable->setItem(row, 0, pidItem);

        auto *nameItem = new QTableWidgetItem(QString::fromStdString(process.name));
        nameItem->setToolTip(tr("The program associated with this process."));
        taskTable->setItem(row, 1, nameItem);

        auto *stateItem = new QTableWidgetItem(
            QString(QChar::fromLatin1(process.state)));
        stateItem->setToolTip(processStateDescription(process.state));
        taskTable->setItem(row, 2, stateItem);

        auto *ramItem = new QTableWidgetItem(
            QString::number(process.residentMemKB));
        ramItem->setToolTip(
            tr("Physical RAM currently being used by this process, measured in KB."));
        taskTable->setItem(row, 3, ramItem);

        auto *virtualMemoryItem = new QTableWidgetItem(
            QString::number(process.virtMemKB));
        virtualMemoryItem->setToolTip(
            tr("Virtual memory reserved by this process, measured in KB."));
        taskTable->setItem(row, 4, virtualMemoryItem);

        auto *threadsItem = new QTableWidgetItem(
            QString::number(process.threadCount));
        threadsItem->setToolTip(
            tr("The number of threads working inside this process. Threads help a program perform multiple tasks concurrently."));
        taskTable->setItem(row, 5, threadsItem);
    }

    taskTable->resizeColumnsToContents();
}

void MainWindow::populateOpenedApplications()
{
    if (openedApplicationsTable == nullptr)
        return;

    const auto &tasks = manager.getTasks();
    const auto currentUser = getuid();
    openedApplicationsTable->setRowCount(0);

    std::unordered_map<pid_t, const task *> tasksByPid;
    for (const task &process : tasks)
        tasksByPid.emplace(process.pid, &process);

    for (const task &process : tasks) {
        if (process.uid != currentUser ||
            isBackgroundService(process.name) ||
            isApplicationSubprocess(process, tasksByPid, currentUser))
            continue;

        const int row = openedApplicationsTable->rowCount();
        openedApplicationsTable->insertRow(row);

        const QString application = QString::fromStdString(process.name);
        const QString command = QString::fromStdString(process.command);
        auto *applicationItem = new QTableWidgetItem(application);
        applicationItem->setToolTip(application);
        openedApplicationsTable->setItem(row, 0, applicationItem);

        auto *pidItem = new QTableWidgetItem(QString::number(process.pid));
        openedApplicationsTable->setItem(row, 1, pidItem);

        auto *commandItem = new QTableWidgetItem(command.isEmpty()
                                                     ? tr("Unknown")
                                                     : command);
        commandItem->setToolTip(command);
        openedApplicationsTable->setItem(row, 2, commandItem);

        auto *stateItem = new QTableWidgetItem(
            QString(QChar::fromLatin1(process.state)));
        stateItem->setToolTip(processStateDescription(process.state));
        openedApplicationsTable->setItem(row, 3, stateItem);

        openedApplicationsTable->setItem(
            row, 4, new QTableWidgetItem(QString::number(process.residentMemKB)));
    }

    openedApplicationsTable->resizeColumnsToContents();
    // Keep long executable names from pushing the useful process details off
    // screen. QTableWidget will render text that does not fit with an ellipsis;
    // the complete name remains available in the item's tooltip.
    openedApplicationsTable->setColumnWidth(0, 180);
    openedApplicationsTable->setColumnWidth(1, 75);
    openedApplicationsTable->setColumnWidth(2, 260);
    openedApplicationsTable->setColumnWidth(3, 70);
    openedApplicationsTable->setColumnWidth(4, 90);
}

void MainWindow::showSelectedTaskInfo()
{
    QTableWidget *selectedTable = pages->currentIndex() == 2
                                      ? openedApplicationsTable
                                      : taskTable;
    const int row = selectedTable->currentRow();
    const auto &tasks = manager.getTasks();

    if (row < 0 || row >= static_cast<int>(tasks.size())) {
        QMessageBox::information(this, tr("Task information"), tr("Select a task first."));
        return;
    }

    bool foundProcess = false;
    task selectedProcess;

    // The applications table is filtered, so its row number does not match
    // the row number in the complete process list. Use the displayed PID to
    // locate the original task instead.
    const int pidColumn = selectedTable == openedApplicationsTable ? 1 : 0;
    const auto *pidItem = selectedTable->item(row, pidColumn);
    if (pidItem != nullptr) {
        bool pidIsValid = false;
        const pid_t selectedPid = pidItem->text().toInt(&pidIsValid);
        if (pidIsValid) {
            for (const task &candidate : tasks) {
                if (candidate.pid == selectedPid) {
                    selectedProcess = candidate;
                    foundProcess = true;
                    break;
                }
            }
        }
    }

    if (!foundProcess) {
        QMessageBox::information(this, tr("Task information"),
                                 tr("The selected task is no longer running."));
        return;
    }

    const task &process = selectedProcess;
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Task information"));
    dialog.setModal(true);

    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    const auto addInfoRow = [form](const QString &label,
                                   const QString &value,
                                   const QString &description,
                                   bool compact = false) {
        auto *labelWidget = new QLabel(label);
        labelWidget->setToolTip(description);

        auto *valueLabel = new QLabel;
        const QString displayedValue = compact
                                           ? QFontMetrics(valueLabel->font())
                                                 .elidedText(value, Qt::ElideRight, 420)
                                           : value;
        valueLabel->setText(displayedValue);
        valueLabel->setToolTip(value + QStringLiteral("\n") + description);
        form->addRow(labelWidget, valueLabel);
    };

    addInfoRow(tr("PID:"), QString::number(process.pid),
               tr("The unique process ID assigned to this running program."));
    addInfoRow(tr("Parent PID:"), QString::number(process.parentPiD),
               tr("The process ID of the program that started this process."));
    addInfoRow(tr("User ID:"), QString::number(process.uid),
               tr("The user account that owns this process."));
    addInfoRow(tr("Name:"), QString::fromStdString(process.name),
               tr("The program or process name."), true);
    addInfoRow(tr("Command:"), QString::fromStdString(process.command),
               tr("The full command and arguments used to start the process."), true);
    addInfoRow(tr("Executable:"), QString::fromStdString(process.exec),
               tr("The path to the executable file running this process."), true);
    addInfoRow(tr("State:"), QString(QChar::fromLatin1(process.state)),
               processStateDescription(process.state));
    addInfoRow(tr("User CPU ticks:"), QString::number(process.userCpuTicks),
               tr("CPU time spent running the process in user space."));
    addInfoRow(tr("System CPU ticks:"), QString::number(process.systemCpuTicks),
               tr("CPU time spent running the process in the operating system."));
    addInfoRow(tr("Resident memory (KB):"), QString::number(process.residentMemKB),
               tr("Physical RAM currently being used by this process."));
    addInfoRow(tr("Virtual memory (KB):"), QString::number(process.virtMemKB),
               tr("Virtual address space reserved by this process."));
    addInfoRow(tr("Threads:"), QString::number(process.threadCount),
               tr("The number of threads working inside this process."));
    layout->addLayout(form);

    auto *closeButton = new QPushButton(tr("Close"));
    closeButton->setDefault(true);
    layout->addWidget(closeButton);
    connect(closeButton, &QPushButton::clicked,
            &dialog, &QDialog::accept);

    dialog.adjustSize();
    dialog.exec();
}
