#include "HudWindow.h"
#include "Config.h"
#include "DashboardPanel.h"
#include "HistoryLog.h"
#include "TimeseriesChart.h"
#include "Theme.h"
#include "WallpaperArt.h"
#include "platform/PlatformFactory.h"
#include "ProcessActions.h"
#include "CloudStatus.h"
#include "FleetStatus.h"
#include "TickBudget.h"
#include "Sparkline.h"

#include <QApplication>
#include <QClipboard>
#include <QColorDialog>
#include <QDateTime>
#include <QDir>
#include <QTemporaryDir>
#include <QCheckBox>
#include <QComboBox>
#include <QSpinBox>
#include <QToolButton>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QListWidget>
#include <QSlider>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QGuiApplication>
#include <QPushButton>
#include <QTimer>
#include <QScreen>
#include <QScrollArea>
#include <QSettings>
#include <QStackedWidget>
#include <QTreeWidget>
#include <QHeaderView>
#include <QThread>
#include <QTreeWidgetItem>

#include <cstdio>
#include <memory>

static DisplaySnapshot makeSnapshot(const char *app,
                                    const char *pid,
                                    const char *cpu,
                                    const char *mem,
                                    const char *status) {
    DisplaySnapshot s;
    s.appName = QString::fromUtf8(app);
    s.pid = QString::fromUtf8(pid);
    s.cpu = QString::fromUtf8(cpu);
    s.memory = QString::fromUtf8(mem);
    s.status = QString::fromUtf8(status);
    return s;
}

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);

    HudWindow hud;
    hud.ensureConsole();

    int failures = 0;
    auto check = [&failures](bool condition, const char *message) {
        std::printf("%s %s\n", condition ? "PASS" : "FAIL", message);
        // A crash must still show the last check that ran (CTest captures
        // stdout through a pipe, which is block-buffered by default).
        std::fflush(stdout);
        if (!condition) {
            ++failures;
        }
    };

    auto *moreButton = hud.findChild<QPushButton *>(QStringLiteral("moreButton"));
    auto *showHideButton =
        hud.findChild<QPushButton *>(QStringLiteral("showHideButton"));
    auto *compactLabel = hud.findChild<QLabel *>(QStringLiteral("compact"));
    auto *appLabel = hud.findChild<QLabel *>(QStringLiteral("appValue"));
    auto *pidLabel = hud.findChild<QLabel *>(QStringLiteral("pidValue"));
    auto *cpuLabel = hud.findChild<QLabel *>(QStringLiteral("cpuValue"));
    auto *memLabel = hud.findChild<QLabel *>(QStringLiteral("memoryValue"));
    auto *statusLabel = hud.findChild<QLabel *>(QStringLiteral("status"));

    check(moreButton != nullptr, "MORE/LESS button exists");
    check(showHideButton != nullptr, "HIDE/SHOW button exists");
    check(hud.findChild<QPushButton *>(QStringLiteral("freezeButton")) == nullptr,
          "FRZ button removed");
    check(compactLabel != nullptr, "compact summary label exists");
    check(appLabel != nullptr && pidLabel != nullptr && cpuLabel != nullptr
              && memLabel != nullptr && statusLabel != nullptr,
          "all metric labels exist");
    check(hud.findChild<QLabel *>(QStringLiteral("tick")) == nullptr,
          "temporary tick label removed");

    bool hasMemCaption = false;
    for (auto *label : hud.findChildren<QLabel *>()) {
        if (label->text() == QStringLiteral("MEM (RSS)")) {
            hasMemCaption = true;
        }
    }
    check(hasMemCaption, "metrics caption reads MEM (RSS)");
    check(compactLabel != nullptr
              && compactLabel->text().contains(QStringLiteral("MEM(RSS)")),
          "compact line labels memory as MEM(RSS)");

    if (appLabel && pidLabel && cpuLabel && memLabel && statusLabel) {
        hud.setSnapshot(makeSnapshot("alpha", "123", "17%", "8 MB", "WARN"));
        check(appLabel->text() == QStringLiteral("alpha"), "snapshot app rendered");
        check(pidLabel->text() == QStringLiteral("123"), "snapshot pid rendered");
        check(cpuLabel->text() == QStringLiteral("17%"), "snapshot cpu rendered");
        check(memLabel->text() == QStringLiteral("8 MB"), "snapshot mem rendered");
        check(statusLabel->text() == QStringLiteral("APP WARN"),
              "snapshot status rendered");
        check(compactLabel != nullptr
                  && compactLabel->text().contains(QStringLiteral("alpha")),
              "compact line reflects snapshot");

        QLabel *appPtrBefore = appLabel;
        hud.setSnapshot(makeSnapshot("beta", "999", "3%", "1 MB", "OK"));
        QLabel *appPtrAfter = hud.findChild<QLabel *>(QStringLiteral("appValue"));
        check(appPtrBefore == appPtrAfter,
              "widget not recreated on snapshot update");
        check(appLabel->text() == QStringLiteral("beta"),
              "snapshot update applied");
    }

    if (showHideButton && compactLabel) {
        check(showHideButton->text() == QStringLiteral("HIDE"),
              "HIDE/SHOW starts as HIDE");
        showHideButton->click();
        check(showHideButton->text() == QStringLiteral("SHOW"),
              "HIDE click -> SHOW");
        check(compactLabel->isVisibleTo(&hud), "compact summary shown");
        showHideButton->click();
        check(!compactLabel->isVisibleTo(&hud), "compact summary hidden again");
    }

    if (moreButton) {
        check(moreButton->text() == QStringLiteral("CONSOLE"),
              "CONSOLE/COLLAPSE starts as CONSOLE");
        moreButton->click();
        check(moreButton->text() == QStringLiteral("COLLAPSE"),
              "CONSOLE click -> COLLAPSE");
        moreButton->click();
    }

    auto *moreButton2 = hud.findChild<QPushButton *>(QStringLiteral("moreButton"));
    auto *panel = hud.findChild<DashboardPanel *>();
    check(panel != nullptr, "dashboard panel exists inside the overlay");
    check(!hud.isExpanded() && panel->isHidden(),
          "overlay starts collapsed with panel hidden");
    check(hud.findChild<QLabel *>(QStringLiteral("details")) == nullptr,
          "inline DIAGNOSIS panel removed");

    auto *pinButton = hud.findChild<QPushButton *>(QStringLiteral("pinButton"));
    check(pinButton != nullptr, "PIN button exists");
    int pinRequested = 0;
    bool unpinRequested = false;
    QObject::connect(&hud, &HudWindow::focusPinRequested,
                     [&pinRequested](int pid) { pinRequested = pid; });
    QObject::connect(&hud, &HudWindow::focusUnpinRequested,
                     [&unpinRequested]() { unpinRequested = true; });

    DisplaySnapshot focused = makeSnapshot("alpha", "123", "17%", "8 MB", "OK");
    focused.focusAvailable = true;
    focused.focusProvider = QStringLiteral("gnome-pidfile");
    hud.setSnapshot(focused);
    if (pinButton) {
        check(pinButton->isEnabled(), "PIN enabled with a focused app");
        check(pinButton->text() == QStringLiteral("PIN"),
              "PIN starts unpinned");
        pinButton->click();
        check(pinRequested == 123, "PIN requests the focused pid");
    }
    DisplaySnapshot pinned = focused;
    pinned.focusPinned = true;
    pinned.focusProvider = QStringLiteral("pinned");
    hud.setSnapshot(pinned);
    if (pinButton) {
        check(pinButton->text() == QStringLiteral("UNPIN"),
              "pinned snapshot shows UNPIN");
        pinButton->click();
        check(unpinRequested, "UNPIN requests live focus");
    }
    hud.setSnapshot(makeSnapshot("--", "--", "--", "--", "no-focus"));
    if (pinButton) {
        check(!pinButton->isEnabled(), "PIN disabled without focus");
    }

    if (panel != nullptr) {
        auto *focusStatus =
            panel->findChild<QLabel *>(QStringLiteral("ddFocusStatus"));
        auto *focusSetup =
            panel->findChild<QPushButton *>(QStringLiteral("ddFocusSetup"));
        check(focusStatus != nullptr && focusSetup != nullptr,
              "Settings FOCUS card exists");
        bool setupRequested = false;
        QObject::connect(panel, &DashboardPanel::focusBridgeSetupRequested,
                         [&setupRequested]() { setupRequested = true; });
        panel->setFocusStatus(QStringLiteral("focus  off - test"), true);
        check(focusStatus != nullptr
                  && focusStatus->text() == QStringLiteral("focus  off - test"),
              "focus status rendered");
        check(focusSetup != nullptr && !focusSetup->isHidden(),
              "setup button shown when needed");
        const QByteArray oldDesktop = qgetenv("XDG_CURRENT_DESKTOP");
        qputenv("XDG_CURRENT_DESKTOP", "test-no-desktop");
        if (focusSetup) {
            focusSetup->click();
        }
        if (oldDesktop.isEmpty()) {
            qunsetenv("XDG_CURRENT_DESKTOP");
        } else {
            qputenv("XDG_CURRENT_DESKTOP", oldDesktop);
        }
        check(setupRequested, "setup button requests the bridge");
        panel->setFocusStatus(QStringLiteral("focus  live"), false);
        check(focusSetup != nullptr && focusSetup->isHidden(),
              "setup button hidden when live");
    }

    DisplaySnapshot withProcs = makeSnapshot("alpha", "123", "17%", "8 MB", "OK");
    withProcs.rssKb = 8192;
    withProcs.vmsKb = 9216;
    withProcs.swapKb = 0;
    withProcs.sharedKb = 1024;
    ProcessRow root;
    root.pid = 123;
    root.depth = 0;
    root.threads = 5;
    root.fds = 12;
    root.cpuPercent = 12.5;
    root.name = QStringLiteral("alpha");
    root.memory = QStringLiteral("8 MB");
    root.netRxPerSec = 2048.0;
    root.diskReadPerSec = 4096.0;
    root.diskWritePerSec = 1048576.0;
    root.listenPorts = {8080};
    ProcessRow child;
    child.pid = 124;
    child.depth = 1;
    child.threads = 3;
    child.fds = 7;
    child.name = QStringLiteral("alpha-child");
    child.memory = QStringLiteral("4 MB");
    withProcs.processes = {root, child};
    ConnectionRow conn;
    conn.proto = QStringLiteral("tcp");
    conn.local = QStringLiteral("127.0.0.1:40014");
    conn.remote = QStringLiteral("127.0.0.1:53");
    conn.state = QStringLiteral("ESTABLISHED");
    withProcs.connections = {conn};
    withProcs.cgroupAvailable = true;
    withProcs.cgroupVersion = QStringLiteral("v2");
    withProcs.cgroupPath = QStringLiteral("/user.slice/app.scope");
    withProcs.cgroupMemUsage = 100ULL * 1024 * 1024;
    withProcs.cgroupMemLimit = 512LL * 1024 * 1024;
    withProcs.hostAvailable = true;
    withProcs.hostCpuPercent = 23.0;
    withProcs.hostMemAvailableKb = 4ULL * 1024 * 1024;
    withProcs.hostDiskFreeBytes = 100ULL * 1024 * 1024 * 1024;
    withProcs.hostNetRxPerSec = 2048.0;
    withProcs.hostNetTxPerSec = 1024.0;
    withProcs.hostLoad1 = 0.42;
    withProcs.focusThreads = 5;
    withProcs.focusFds = 12;
    withProcs.focusVolCtx = 100;
    withProcs.focusInvolCtx = 3;
    withProcs.focusOpenFiles = {QStringLiteral("/dev/null"),
                                QStringLiteral("socket:[999]")};
    withProcs.listeningPorts = {QStringLiteral("tcp 0.0.0.0:631")};
    withProcs.dependencies = {QStringLiteral("/usr/lib/libc.so.6")};
    withProcs.instrumentation = {QStringLiteral("datadog"),
                                 QStringLiteral("opentelemetry")};
    EndpointRow endpoint;
    endpoint.proto = QStringLiteral("tcp");
    endpoint.addr = QStringLiteral("0.0.0.0");
    endpoint.port = 5432;
    endpoint.exposure = QStringLiteral("public");
    endpoint.service = QStringLiteral("postgres");
    endpoint.database = true;
    withProcs.endpoints = {endpoint};
    withProcs.dbConnections = {
        QStringLiteral("127.0.0.1:5000 -> 127.0.0.1:5432 (postgres)")};
    withProcs.socketStateCounts = {qMakePair(QStringLiteral("ESTABLISHED"), 12)};
    InterfaceRow ifaceRow;
    ifaceRow.name = QStringLiteral("eth0");
    ifaceRow.rxPerSec = 2048.0;
    ifaceRow.txPerSec = 1024.0;
    withProcs.interfaces = {ifaceRow};
    withProcs.processNetAvailable = true;
    withProcs.processNetTracked = 11;
    withProcs.processNetUnattributed = 35;
    withProcs.focusNetRxPerSec = 2048.0;
    withProcs.focusNetTxPerSec = 512.0;
    ProcessNetTalker talker;
    talker.pid = 123;
    talker.sockets = 2;
    talker.name = QStringLiteral("alpha");
    talker.rxPerSec = 2048.0;
    talker.txPerSec = 512.0;
    talker.listenPorts = {8080};
    withProcs.processNetTalkers = {talker};
    ProcessNetConnection connAlpha;
    connAlpha.pid = 123;
    connAlpha.name = QStringLiteral("alpha");
    connAlpha.proto = QStringLiteral("tcp4");
    connAlpha.local = QStringLiteral("10.0.0.5:50000");
    connAlpha.remote = QStringLiteral("1.2.3.4:443");
    connAlpha.state = QStringLiteral("ESTABLISHED");
    connAlpha.count = 3;
    ProcessNetConnection connNginx;
    connNginx.pid = 42;
    connNginx.name = QStringLiteral("nginx");
    connNginx.proto = QStringLiteral("tcp4");
    connNginx.local = QStringLiteral("*");
    connNginx.remote = QStringLiteral("*");
    connNginx.state = QStringLiteral("LISTEN");
    connNginx.count = 1;
    withProcs.processConnections = {connAlpha, connNginx};
    withProcs.processDiskAvailable = true;
    withProcs.processDiskScanning = true;
    withProcs.processDiskTracked = 9;
    withProcs.processDiskUnreadable = 41;
    withProcs.processDiskReadPerSec = 8192.0;
    withProcs.processDiskWritePerSec = 2097152.0;
    ProcessDiskConsumer diskConsumer;
    diskConsumer.pid = 321;
    diskConsumer.name = QStringLiteral("dd");
    diskConsumer.readPerSec = 0.0;
    diskConsumer.writePerSec = 2097152.0;
    withProcs.processDiskTop = {diskConsumer};

    GpuDevice gpuDev;
    gpuDev.index = 0;
    gpuDev.vendor = QStringLiteral("intel");
    gpuDev.name = QStringLiteral("Iris Xe");
    gpuDev.driver = QStringLiteral("i915");
    gpuDev.utilPercent = 42.0;
    gpuDev.memUsed = 2ULL * 1024 * 1024 * 1024;
    gpuDev.memTotal = 8ULL * 1024 * 1024 * 1024;
    gpuDev.tempC = 61.0;
    gpuDev.clockMhz = 1100;
    GpuProcess gpuProc;
    gpuProc.pid = 4242;
    gpuProc.name = QStringLiteral("game");
    gpuProc.busyPercent = 33.0;
    gpuProc.memBytes = 512ULL * 1024 * 1024;
    gpuProc.engines = QStringLiteral("render 33%");
    withProcs.gpu.ok = true;
    withProcs.gpu.vendor = QStringLiteral("intel");
    withProcs.gpu.devices = {gpuDev};
    withProcs.gpu.processes = {gpuProc};
    withProcs.gpuClientsAvailable = true;

    SensorChip cpuChip;
    cpuChip.name = QStringLiteral("coretemp");
    SensorReading pkgTemp;
    pkgTemp.chip = cpuChip.name;
    pkgTemp.key = QStringLiteral("temp1");
    pkgTemp.label = QStringLiteral("Package id 0");
    pkgTemp.kind = SensorKind::Temperature;
    pkgTemp.value = 87.0;
    pkgTemp.hasCrit = true;
    pkgTemp.crit = 100.0;
    SensorReading cpuFan;
    cpuFan.chip = cpuChip.name;
    cpuFan.key = QStringLiteral("fan1");
    cpuFan.label = QStringLiteral("cpu fan");
    cpuFan.kind = SensorKind::Fan;
    cpuFan.value = 3200.0;
    cpuChip.readings = {pkgTemp, cpuFan};
    SensorChip nvmeChip;
    nvmeChip.name = QStringLiteral("nvme");
    SensorReading nvmeTemp;
    nvmeTemp.chip = nvmeChip.name;
    nvmeTemp.key = QStringLiteral("temp1");
    nvmeTemp.label = QStringLiteral("Composite");
    nvmeTemp.kind = SensorKind::Temperature;
    nvmeTemp.value = 44.0;
    nvmeChip.readings = {nvmeTemp};
    SensorChip battChip;
    battChip.name = QStringLiteral("BAT0");
    SensorReading battPower;
    battPower.chip = battChip.name;
    battPower.key = QStringLiteral("power1");
    battPower.label = QStringLiteral("battery");
    battPower.kind = SensorKind::Power;
    battPower.value = 12.5;
    battChip.readings = {battPower};
    withProcs.sensors.chips = {cpuChip, nvmeChip, battChip};
    BatteryReading battery;
    battery.name = QStringLiteral("BAT0");
    battery.model = QStringLiteral("Primary");
    battery.manufacturer = QStringLiteral("HP");
    battery.technology = QStringLiteral("Li-ion");
    battery.state = BatteryState::Discharging;
    battery.capacityPercent = 15;
    battery.energyNowWh = 5.7;
    battery.energyFullWh = 38.1;
    battery.energyDesignWh = 41.0;
    battery.powerW = 8.2;
    battery.voltageV = 12.4;
    battery.cycleCount = 93;
    battery.timeToEmptyMin = 41;
    withProcs.sensors.batteries = {battery};
    AdapterReading adapter;
    adapter.name = QStringLiteral("ADP1");
    adapter.online = false;
    withProcs.sensors.adapters = {adapter};
    recomputeSensorTotals(withProcs.sensors);
    withProcs.sensors.available = true;
    hud.setSnapshot(withProcs);

    auto *dashApp = hud.findChild<QLabel *>(QStringLiteral("ddApp"));
    auto *dashCpu = hud.findChild<QLabel *>(QStringLiteral("ddCpu"));
    auto *dashMem = hud.findChild<QLabel *>(QStringLiteral("ddMem"));
    auto *dashStatus = hud.findChild<QLabel *>(QStringLiteral("ddStatus"));
    auto *dashMemDetail = hud.findChild<QLabel *>(QStringLiteral("ddMemDetail"));
    auto *dashProcs = hud.findChild<QTreeWidget *>(QStringLiteral("ddProcs"));

    check(dashApp != nullptr && dashApp->text() == QStringLiteral("alpha"),
          "panel shows app name");
    check(dashCpu != nullptr && dashCpu->text() == QStringLiteral("17%"),
          "panel shows cpu");
    check(dashMem != nullptr && dashMem->text() == QStringLiteral("8 MB"),
          "panel shows memory");
    check(dashStatus != nullptr && dashStatus->text() == QStringLiteral("OK"),
          "panel shows status");
    check(dashMemDetail != nullptr
              && dashMemDetail->text().contains(QStringLiteral("RSS")),
          "panel shows memory breakdown");
    check(dashProcs != nullptr && dashProcs->topLevelItemCount() == 1,
          "panel process tree has one root");
    check(dashProcs != nullptr && dashProcs->topLevelItem(0) != nullptr
              && dashProcs->topLevelItem(0)->childCount() == 1
              && dashProcs->topLevelItem(0)->child(0)->text(0)
                     == QStringLiteral("alpha-child"),
          "panel process tree nests child");
    check(dashProcs != nullptr && dashProcs->topLevelItem(0) != nullptr
              && dashProcs->topLevelItem(0)->text(7) == QStringLiteral("5")
              && dashProcs->topLevelItem(0)->text(8) == QStringLiteral("12"),
          "panel process tree shows threads and fds");
    check(dashProcs != nullptr && dashProcs->topLevelItem(0) != nullptr
              && dashProcs->topLevelItem(0)->text(2) == QStringLiteral("12.5%"),
          "panel process tree shows cpu percent");
    check(dashProcs != nullptr && dashProcs->columnCount() == 11,
          "panel process tree has net + disk + ports columns");
    check(dashProcs != nullptr && dashProcs->topLevelItem(0) != nullptr
              && dashProcs->topLevelItem(0)->text(3) == QStringLiteral("2 KB/s")
              && dashProcs->topLevelItem(0)->text(4) == QStringLiteral("--")
              && dashProcs->topLevelItem(0)->text(10) == QStringLiteral("8080"),
          "panel process tree shows net rates and listening ports");
    check(dashProcs != nullptr && dashProcs->topLevelItem(0) != nullptr
              && dashProcs->topLevelItem(0)->text(5) == QStringLiteral("4 KB/s")
              && dashProcs->topLevelItem(0)->text(6)
                     == QStringLiteral("1.0 MB/s"),
          "panel process tree shows block i/o rates per process");

    const bool perProcDisk = systemBackend().capabilities().perProcessDisk;
    const bool perProcDiskScan =
        systemBackend().capabilities().perProcessDiskScan;
    auto *procDiskNote = hud.findChild<QLabel *>(QStringLiteral("ddProcDiskNote"));
    check(procDiskNote != nullptr
              && (perProcDisk
                      ? procDiskNote->text().contains(QStringLiteral("block i/o"))
                      : procDiskNote->text().contains(
                            QStringLiteral("per-process block i/o is Linux-only"))),
          "panel states the block i/o attribution surface per OS");
    auto *diskTopNote = hud.findChild<QLabel *>(QStringLiteral("ddDiskTopNote"));
    auto *diskTop = hud.findChild<QLabel *>(QStringLiteral("ddDiskTop"));
    if (perProcDiskScan) {
        check(diskTopNote != nullptr
                  && diskTopNote->text().contains(QStringLiteral("9 processes"))
                  && diskTopNote->text().contains(
                      QStringLiteral("41 other users")),
              "panel disk card states tracking honesty");
        check(diskTop != nullptr
                  && diskTop->text().contains(QStringLiteral("dd"))
                  && diskTop->text().contains(QStringLiteral("pid 321"))
                  && diskTop->text().contains(QStringLiteral("write 2.0 MB/s")),
              "panel disk card lists top block i/o consumers");
    } else {
        check(diskTopNote != nullptr
                  && diskTopNote->text().contains(
                      QStringLiteral("no per-process block i/o on"))
                  && diskTop != nullptr
                  && diskTop->text() == QStringLiteral("--"),
              "panel gates the top disk card on this OS");
    }


    {
        const bool gpuCapable = systemBackend().capabilities().gpu;
        const bool gpuClients = systemBackend().capabilities().gpuClients;
        const bool gpuProcessData =
            systemBackend().capabilities().gpuProcessData;
        auto *gpuUtil = hud.findChild<QLabel *>(QStringLiteral("ddGpuTileUtil"));
        auto *gpuMem = hud.findChild<QLabel *>(QStringLiteral("ddGpuTileMem"));
        auto *gpuProcs = hud.findChild<QLabel *>(QStringLiteral("ddGpuTileProcs"));
        auto *gpuSummary = hud.findChild<QLabel *>(QStringLiteral("ddGpuSummary"));
        auto *gpuDevices = hud.findChild<QLabel *>(QStringLiteral("ddGpuDevices"));
        auto *gpuNote =
            hud.findChild<QLabel *>(QStringLiteral("ddGpuProcessNote"));
        auto *gpuTable =
            hud.findChild<QTreeWidget *>(QStringLiteral("ddGpuTable"));
        check(gpuUtil != nullptr && gpuMem != nullptr && gpuProcs != nullptr
                  && gpuTable != nullptr,
              "panel builds the gpu tiles and process table");
        if (gpuCapable) {
            check(gpuUtil->text() == QStringLiteral("42.0%")
                      && gpuMem->text()
                             == QStringLiteral("2.0 GB / 8.0 GB")
                      && gpuProcs->text() == QStringLiteral("1"),
                  "panel gpu tiles show utilization, vram and process count");
            check(gpuDevices != nullptr
                      && gpuDevices->text().contains(QStringLiteral("Iris Xe"))
                      && gpuDevices->text().contains(QStringLiteral("1100 MHz")),
                  "panel gpu device card renders the device fields");
            check(gpuTable != nullptr && gpuTable->columnCount() == 5
                      && gpuTable->topLevelItemCount() == 1
                      && gpuTable->topLevelItem(0)->text(0)
                             == QStringLiteral("game")
                      && gpuTable->topLevelItem(0)->text(2)
                             == QStringLiteral("33.0"),
                  "panel gpu table lists the using processes");
            check(gpuSummary != nullptr
                      && gpuSummary->text().contains(
                             QStringLiteral("1 process using the gpu")),
                  "panel gpu summary states the process count");
            check(gpuNote != nullptr
                      && (gpuProcessData
                              ? (gpuClients
                                     ? gpuNote->text().contains(
                                           QStringLiteral("fdinfo"))
                                     : gpuNote->text().contains(
                                           QStringLiteral("system gpu counters")))
                              : gpuNote->text().contains(
                                    QStringLiteral("device usage only"))),
                  "panel gpu note states the per-process surface honestly");
        } else {
            check(gpuUtil->text() == QStringLiteral("--")
                      && gpuTable->topLevelItemCount() == 0
                      && gpuSummary != nullptr
                      && gpuSummary->text().contains(
                             QStringLiteral("no GPU counter found on")),
                  "panel gates the gpu page on unsupported OSes");
        }
    }

    // ---- M79 sensors ----
    {
        auto *hot = hud.findChild<QLabel *>(QStringLiteral("ddSensorTileHot"));
        auto *fans = hud.findChild<QLabel *>(QStringLiteral("ddSensorTileFans"));
        auto *power =
            hud.findChild<QLabel *>(QStringLiteral("ddSensorTilePower"));
        auto *batteryTile =
            hud.findChild<QLabel *>(QStringLiteral("ddSensorTileBattery"));
        auto *summary =
            hud.findChild<QLabel *>(QStringLiteral("ddSensorSummary"));
        auto *tree = hud.findChild<QTreeWidget *>(QStringLiteral("ddSensorTree"));
        auto *battSummary =
            hud.findChild<QLabel *>(QStringLiteral("ddBatterySummary"));
        auto *battDetail =
            hud.findChild<QLabel *>(QStringLiteral("ddBatteryDetail"));
        auto *adapters = hud.findChild<QLabel *>(QStringLiteral("ddAdapters"));
        check(hot != nullptr && fans != nullptr && power != nullptr
                  && batteryTile != nullptr && tree != nullptr,
              "sensors: page builds tiles and the readings tree");
        check(hot->text() == QStringLiteral("87.0 \u00b0C")
                  && hot->styleSheet().contains(QStringLiteral("#"))
                  && fans->text() == QStringLiteral("3200 rpm")
                  && power->text() == QStringLiteral("12.5 W"),
              "sensors: tiles show hottest, fan and power");
        check(batteryTile->text() == QStringLiteral("15%"),
              "sensors: battery tile shows the charge, state stays in the card");
        check(summary->text().contains(QStringLiteral("3 chips"))
                  && summary->text().contains(QStringLiteral("hottest 87.0"))
                  && summary->text().contains(QStringLiteral("fan max 3200")),
              "sensors: summary states the hwmon totals");
        check(tree->columnCount() == 4 && tree->topLevelItemCount() == 4,
              "sensors: tree lists temperature, fan and power readings");
        bool sawCritRow = false;
        for (int i = 0; i < tree->topLevelItemCount(); ++i) {
            QTreeWidgetItem *item = tree->topLevelItem(i);
            if (item->text(1) == QStringLiteral("Package id 0")
                && item->text(3).startsWith(QStringLiteral("crit 100.0"))) {
                sawCritRow = true;
            }
        }
        check(sawCritRow, "sensors: a crit threshold renders in the limit cell");
        check(battSummary->text().contains(QStringLiteral("BAT0 15%"))
                  && battSummary->text().contains(
                      QStringLiteral("discharging"))
                  && battSummary->text().contains(QStringLiteral("HP Primary")),
              "sensors: battery summary states charge, state and identity");
        check(battDetail->text().contains(QStringLiteral("health 93%"))
                  && battDetail->text().contains(QStringLiteral("cycles     93"))
                  && battDetail->text().contains(QStringLiteral("8.20 W"))
                  && battDetail->text().contains(QStringLiteral("41m left")),
              "sensors: battery detail states health, cycles and power");
        check(adapters->text() == QStringLiteral("ac: ADP1 offline"),
              "sensors: adapter line states the AC state");

        DisplaySnapshot emptySensors = withProcs;
        emptySensors.sensors = SensorsSnapshot{};
        emptySensors.sensors.note = QStringLiteral(
            "battery: no system battery reported (desktop or VM)");
        hud.setSnapshot(emptySensors);
        check(summary->text().contains(QStringLiteral("no system battery"))
                  && hot->text() == QStringLiteral("--")
                  && tree->topLevelItemCount() == 0,
              "sensors: an empty snapshot keeps the honest note, no fake rows");

        // The low battery in the fixture would fire the battery_low monitor
        // and pollute the incident counts the silence test compares, so the
        // shared fixture goes back to "no sensor surface" afterwards.
        withProcs.sensors = SensorsSnapshot{};
        hud.setSnapshot(withProcs);
    }

    {
        auto *railForHistory =
            hud.findChild<QListWidget *>(QStringLiteral("ddRail"));
        int historyRow = -1;
        int timelineRow = -1;
        int costRow = -1;
        if (railForHistory != nullptr) {
            for (int i = 0; i < railForHistory->count(); ++i) {
                const QString text = railForHistory->item(i)->text();
                if (text == QStringLiteral("History")) {
                    historyRow = i;
                } else if (text == QStringLiteral("Timeline")) {
                    timelineRow = i;
                } else if (text == QStringLiteral("Cost")) {
                    costRow = i;
                }
            }
        }
        check(historyRow >= 0 && timelineRow == historyRow + 1
                  && costRow == timelineRow + 1,
              "rail inserts Timeline between History and Cost");

        auto *histSamples =
            hud.findChild<QLabel *>(QStringLiteral("ddHistTileSamples"));
        auto *histSpan =
            hud.findChild<QLabel *>(QStringLiteral("ddHistTileSpan"));
        auto *histDisk =
            hud.findChild<QLabel *>(QStringLiteral("ddHistTileDisk"));
        auto *histInterval =
            hud.findChild<QLabel *>(QStringLiteral("ddHistTileInterval"));
        auto *histSummary =
            hud.findChild<QLabel *>(QStringLiteral("ddHistSummary"));
        auto *histPos = hud.findChild<QLabel *>(QStringLiteral("ddHistPos"));
        auto *histDetail =
            hud.findChild<QLabel *>(QStringLiteral("ddHistDetail"));
        auto detailText = [&hud]() {
            QString joined;
            for (QLabel *label : hud.findChildren<QLabel *>()) {
                if (label->objectName().startsWith(
                        QStringLiteral("ddHistDetail"))) {
                    joined += label->text() + QLatin1Char(' ');
                }
            }
            return joined;
        };
        auto *histSlider =
            hud.findChild<QSlider *>(QStringLiteral("ddHistSlider"));
        check(histSamples != nullptr && histSpan != nullptr
                  && histDisk != nullptr && histInterval != nullptr
                  && histSummary != nullptr && histPos != nullptr
                  && histDetail != nullptr && histSlider != nullptr,
              "panel builds the history tiles, card and rewind scrubber");

        QList<int> seeks;
        QObject::connect(panel, &DashboardPanel::historySeekRequested,
                         [&seeks](int index) { seeks.append(index); });

        HistoryViewInfo view;
        view.enabled = true;
        view.path = QStringLiteral("/tmp/history.ring");
        view.count = 900;
        view.capacity = 3600;
        view.bytes = 97264;
        view.spanMs = 900000;
        view.intervalMs = 1000;
        view.newestMs = 1799000000000LL;
        for (int i = 0; i < 4; ++i) {
            ExportRow row;
            row.atMs = 1793009000000LL + i * 1000;
            row.hostCpuPercent = 20.0 + i;
            row.hostMemAvailableKb = 4194304;
            view.window.append(row);
        }
        // publishHistory() re-reads the ring only every fifth tick; the
        // empty-window ticks must leave the stored charts alone.
        railForHistory->setCurrentRow(27);
        panel->setHistoryView(view);
        QList<QPair<TimeseriesChart *, int>> before;
        for (TimeseriesChart *chart :
             hud.findChildren<TimeseriesChart *>()) {
            before.append({chart, chart->sampleCount()});
        }
        HistoryViewInfo emptyWindow = view;
        emptyWindow.window.clear();
        emptyWindow.newestMs = 0;
        panel->setHistoryView(emptyWindow);
        bool kept = false;
        bool dropped = false;
        for (const auto &entry : before) {
            const int now = entry.first->sampleCount();
            kept = kept || (entry.second == 4 && now == 4);
            dropped = dropped || now < entry.second;
        }
        check(kept && !dropped,
              "an empty history window does not blank the stored charts");
        panel->setHistoryView(view);

        panel->setHistoryView(view);
        check(histSamples->text().contains(QStringLiteral("900"))
                  && histSamples->text().contains(QStringLiteral("/3600"))
                  && histSpan->text() == QStringLiteral("15 min")
                  && histInterval->text() == QStringLiteral("1 s"),
              "panel history tiles state samples, span and interval");
        check(!histDisk->text().isEmpty() && histDisk->text() != QStringLiteral("--"),
              "panel history tile states the on-disk footprint");
        check(histSummary->text().contains(QStringLiteral("900/3600 samples (25%)"))
                  && histSummary->text().contains(QStringLiteral("15 min"))
                  && histSummary->text().contains(QStringLiteral("history.ring")) == false,
              "panel history card summarizes the stored ring");

        // Two tiers: the 1 H ring and the 24 H ring, with the selector saying
        // which window is on screen. A ring that is not open disables its
        // button instead of pretending.
        auto *tierHour = hud.findChild<QPushButton *>(
            QStringLiteral("ddHistTierHour"));
        auto *tierDay = hud.findChild<QPushButton *>(
            QStringLiteral("ddHistTierDay"));
        check(tierHour != nullptr && tierDay != nullptr
                  && tierHour->isChecked() && !tierDay->isChecked()
                  && !tierDay->isEnabled(),
              "the 24 h tier is disabled when its ring is not open");
        HistoryViewInfo longView = view;
        longView.tier = 1;
        longView.longTierAvailable = true;
        longView.intervalMs = 15000;
        longView.capacity = 5760;
        panel->setHistoryView(longView);
        check(tierDay->isChecked() && !tierHour->isChecked()
                  && tierDay->isEnabled()
                  && histInterval->text() == QStringLiteral("15 s"),
              "the 24 h tier renders its own interval");
        QList<int> tiers;
        QObject::connect(panel, &DashboardPanel::historyTierRequested,
                         [&tiers](int tier) { tiers.append(tier); });
        tierHour->click();
        check(!tiers.isEmpty() && tiers.last() == 0 && tierHour->isChecked(),
              "the tier buttons ask the owner for the other ring");
        panel->setHistoryView(view);
        check(histSlider->maximum() == 899 && histSlider->value() == 899
                  && histSlider->isEnabled(),
              "panel scrubber spans the stored window and rests on the newest");

        histSlider->setValue(10);
        check(!seeks.isEmpty() && seeks.last() == 10,
              "panel scrubber asks the owner for a rewound sample");

        HistoryViewInfo disabledView;
        panel->setHistoryView(disabledView);
        check(histSummary->text().contains(QStringLiteral("history: disabled"))
                  && histSamples->text() == QStringLiteral("--")
                  && !histSlider->isEnabled(),
              "panel states a disabled history honestly");

        panel->setHistoryView(view);
        panel->setHistorySelection(
            historyPositionText(10, 900, HistoryRecord{}, false),
            historyRecordText(HistoryRecord{}));
        check(histPos->text().contains(QStringLiteral("11/900"))
                  && detailText().contains(QStringLiteral("--")),
              "panel renders the selected sample position and detail");

        HistoryRecord selected;
        selected.atMs = 1793009010000LL;
        selected.appName = QStringLiteral("firefox");
        selected.pid = 4242;
        selected.hostCpuPercent = 41.5;
        selected.hostMemAvailableKb = 4194304;
        selected.tcpCurrEstab = 12;
        panel->setHistorySelection(
            historyPositionText(10, 900, selected, false),
            historyRecordText(selected));

        check(histPos->text().contains(QStringLiteral("rewound"))
                  && detailText().contains(QStringLiteral("firefox"))
                  && detailText().contains(QStringLiteral("estab 12"))
                  && !detailText().contains(QStringLiteral("%1")),
              "panel renders a rewound sample without placeholders");

        seeks.clear();
        auto *firstButton =
            hud.findChild<QPushButton *>(QStringLiteral("ddHistFirst"));
        auto *prevButton =
            hud.findChild<QPushButton *>(QStringLiteral("ddHistPrev"));
        auto *nextButton =
            hud.findChild<QPushButton *>(QStringLiteral("ddHistNext"));
        auto *lastButton =
            hud.findChild<QPushButton *>(QStringLiteral("ddHistLast"));
        check(firstButton != nullptr && prevButton != nullptr
                  && nextButton != nullptr && lastButton != nullptr,
              "panel offers first/prev/next/latest rewind controls");
        histSlider->setValue(400);
        seeks.clear();
        nextButton->click();
        check(!seeks.isEmpty() && seeks.last() == 401
                  && histSlider->value() == 401,
              "next step walks one stored sample forward");
        prevButton->click();
        check(!seeks.isEmpty() && seeks.last() == 400,
              "prev step walks one stored sample back");
        firstButton->click();
        check(!seeks.isEmpty() && seeks.last() == 0,
              "first jumps to the oldest stored sample");
        lastButton->click();
        check(!seeks.isEmpty() && seeks.last() == 899,
              "latest jumps back to the live sample");

        {
            // The two rings on disk: the per-tick one and the long one, which
            // takes one sample every N ticks (a clock-free policy, so the
            // cadence cannot drift from the sampler's).
            QTemporaryDir histDir;
            check(histDir.isValid(), "history: a temp dir for the two rings");
            const QString shortPath =
                histDir.path() + QStringLiteral("/history.ring");
            hud.setHistoryStore(shortPath, 8, 4, 3);
            for (int i = 0; i < 7; ++i) {
                DisplaySnapshot tick = withProcs;
                tick.sequence = quint64(900 + i);
                hud.setSnapshot(tick);
            }
            HistoryLog shortRing;
            HistoryLog longRing;
            const bool shortOpen = shortRing.open(shortPath, 8);
            const bool longOpen = longRing.open(historyLongPath(shortPath), 4);
            check(shortOpen && longOpen && shortRing.count() == 7
                      && longRing.count() == 3,
                  "history: the long ring keeps one sample every N ticks");
            panel->historyTierRequested(1);
            check(histSamples->text().contains(QStringLiteral("3")),
                  "history: switching tiers republishes the other ring");
            panel->historyTierRequested(0);
            check(histSamples->text().contains(QStringLiteral("7")),
                  "history: switching back republishes the tick ring");
            hud.setHistoryStore(QString(), 0);
        }
    }

    {
        // M86: the event stream page and its "why did this spike" window.
        auto *tlEvents =
            hud.findChild<QLabel *>(QStringLiteral("ddTlTileEvents"));
        auto *tlErrors =
            hud.findChild<QLabel *>(QStringLiteral("ddTlTileErrors"));
        auto *tlWarnings =
            hud.findChild<QLabel *>(QStringLiteral("ddTlTileWarnings"));
        auto *tlSubjects =
            hud.findChild<QLabel *>(QStringLiteral("ddTlTileSubjects"));
        auto *tlSummary =
            hud.findChild<QLabel *>(QStringLiteral("ddTlSummary"));
        auto *tlWindow = hud.findChild<QLabel *>(QStringLiteral("ddTlWindow"));
        auto *tlEmpty = hud.findChild<QLabel *>(QStringLiteral("ddTlEmpty"));
        auto *tlDetail = hud.findChild<QLabel *>(QStringLiteral("ddTlDetail"));
        auto *tlKind = hud.findChild<QComboBox *>(QStringLiteral("ddTlKind"));
        auto *tlSearch = hud.findChild<QLineEdit *>(QStringLiteral("ddTlSearch"));
        auto *tlClear = hud.findChild<QPushButton *>(QStringLiteral("ddTlClear"));
        auto *tlTable = hud.findChild<QTreeWidget *>(QStringLiteral("ddTlTable"));
        check(tlEvents != nullptr && tlErrors != nullptr && tlWarnings != nullptr
                  && tlSubjects != nullptr && tlSummary != nullptr
                  && tlWindow != nullptr && tlEmpty != nullptr
                  && tlDetail != nullptr && tlKind != nullptr
                  && tlSearch != nullptr && tlClear != nullptr
                  && tlTable != nullptr,
              "panel builds the timeline tiles, filters, table and detail");
        check(tlTable->columnCount() == 5
                  && tlTable->headerItem()->text(0) == QStringLiteral("TIME")
                  && tlTable->headerItem()->text(1) == QStringLiteral("SEV")
                  && tlTable->headerItem()->text(3) == QStringLiteral("SUBJECT"),
              "timeline table carries time, severity, kind, subject and event");

        const qint64 tlNow = 1800000000000LL;
        TimelineViewInfo tlView;
        tlView.enabled = true;
        tlView.markers = true;
        tlView.capacity = 2000;
        tlView.count = 3;
        auto tlMake = [](qint64 atMs, TimelineKind kind,
                         TimelineSeverity severity, const QString &subject,
                         const QString &title) {
            TimelineEvent event;
            event.atMs = atMs;
            event.kind = kind;
            event.severity = severity;
            event.subject = subject;
            event.title = title;
            return event;
        };
        tlView.events = {
            tlMake(tlNow - 3000, TimelineKind::Kubernetes,
                   TimelineSeverity::Info, QStringLiteral("kube:web/pod-1"),
                   QStringLiteral("pod restarted")),
            tlMake(tlNow - 2000, TimelineKind::FileChange,
                   TimelineSeverity::Warning, QStringLiteral("file:/etc/passwd"),
                   QStringLiteral("modified /etc/passwd")),
            tlMake(tlNow - 1000, TimelineKind::Alert, TimelineSeverity::Error,
                   QStringLiteral("monitor:app_cpu"),
                   QStringLiteral("Focused app CPU high"))};
        tlView.oldestMs = tlNow - 3000;
        tlView.newestMs = tlNow - 1000;
        panel->showTimeline();
        panel->setTimeline(tlView);
        check(tlEvents->text() == QStringLiteral("3")
                  && tlErrors->text() == QStringLiteral("1")
                  && tlWarnings->text() == QStringLiteral("1")
                  && tlSubjects->text() == QStringLiteral("3"),
              "timeline tiles count events, errors, warnings and subjects");
        check(tlSummary->text().contains(QStringLiteral("3 events"))
                  && tlSummary->text().contains(QStringLiteral("ring 2,000")),
              "timeline summary states the ring and the severity split");
        check(tlTable->topLevelItemCount() == 3
                  && tlTable->topLevelItem(0)->text(2) == QStringLiteral("alert")
                  && tlTable->topLevelItem(0)->text(1).contains(
                         QStringLiteral("error")),
              "timeline rows are newest first with severity and kind");
        check(tlEmpty->isHidden(),
              "timeline hides the empty state once it has rows");
        check(tlDetail->text().contains(QStringLiteral("monitor:app_cpu"))
                  && tlDetail->text().contains(
                         QStringLiteral("Focused app CPU high")),
              "timeline detail follows the selected row");

        tlKind->setCurrentIndex(tlKind->findData(QStringLiteral("file")));
        check(tlTable->topLevelItemCount() == 1
                  && tlTable->topLevelItem(0)->text(2)
                         == QStringLiteral("file"),
              "the kind picker narrows the stream to one kind");
        tlKind->setCurrentIndex(0);
        tlSearch->setText(QStringLiteral("POD"));
        check(tlTable->topLevelItemCount() == 1
                  && tlTable->topLevelItem(0)->text(2)
                         == QStringLiteral("kube"),
              "the search box narrows the stream by subject or title");
        tlSearch->clear();
        check(tlTable->topLevelItemCount() == 3,
              "clearing the search restores the whole stream");

        TimelineViewInfo tlFocus = tlView;
        tlFocus.focus = true;
        tlFocus.focusMs = tlNow - 1000;
        tlFocus.focusWindowMs = 1000;
        tlFocus.focusEvents = timelineNear(tlView.events, tlFocus.focusMs,
                                           1000, 50);
        panel->setTimeline(tlFocus);
        check(!tlWindow->isHidden()
                  && tlWindow->text().contains(QStringLiteral("+-1s"))
                  && !tlClear->isHidden(),
              "a focused window states its radius and offers a clear");
        check(tlTable->topLevelItemCount() == 2,
              "a focused window lists only the events inside it");

        // The panel outlives this block, so the receiver must not capture a
        // stack local by reference: it fires again on the next clear.
        auto cleared = std::make_shared<int>(0);
        QObject::connect(panel, &DashboardPanel::timelineFocusCleared, panel,
                         [cleared]() { ++*cleared; });
        tlClear->click();
        check(*cleared == 1,
              "clearing the window asks the owner to drop the focus");

        panel->setTimeline(tlView);
        check(tlWindow->isHidden() && tlClear->isHidden(),
              "leaving the window hides its chrome again");

        TimelineViewInfo tlDisabled;
        tlDisabled.enabled = false;
        panel->setTimeline(tlDisabled);
        check(!tlEmpty->isHidden()
                  && tlEmpty->text().contains(QStringLiteral("[timeline]"))
                  && tlSummary->text().contains(
                         QStringLiteral("disabled in [timeline]")),
              "a disabled stream says so on the page and in the summary");

        panel->setTimeline(tlView);

        // Markers: the same ring reaches the live charts as annotation ticks.
        int markedCharts = 0;
        for (TimeseriesChart *chart : hud.findChildren<TimeseriesChart *>()) {
            if (chart->eventCount() > 0) {
                ++markedCharts;
            }
        }
        check(markedCharts > 0,
              "the event ring reaches the charts as annotation ticks");

        TimelineViewInfo tlNoMarkers = tlView;
        tlNoMarkers.markers = false;
        panel->setTimeline(tlNoMarkers);
        int stillMarked = 0;
        for (TimeseriesChart *chart : hud.findChildren<TimeseriesChart *>()) {
            stillMarked += chart->eventCount() > 0 ? 1 : 0;
        }
        check(stillMarked == 0 && markedCharts > 0,
              "markers=false clears the ticks the charts were carrying");

        panel->setTimeline(tlView);

    }

    {
        // The Settings page names the stream's config next to the other
        // collection rows, so "why is nothing here" has an answer on the page.
        DashboardPanel settingsPanel;
        SettingsInfo info;
        info.timelineLine = QStringLiteral(
            "on - ring 2,000 events, window +-90 s, chart markers on");
        settingsPanel.setSettingsInfo(info);
        bool sawTimelineRow = false;
        for (QLabel *label : settingsPanel.findChildren<QLabel *>(
                 QStringLiteral("ddSettingsInfo"))) {
            if (label->text().contains(QStringLiteral("timeline&nbsp;"))
                && label->text().contains(QStringLiteral("ring 2,000 events"))) {
                sawTimelineRow = true;
            }
        }
        check(sawTimelineRow,
              "settings states the timeline ring, window and marker switch");
    }

    {
        // Every page must be a scroll-wrapped page. The Logs view shipped
        // without the wrapper, so its content widget was never managed by a
        // layout: it sized itself to its own hint and rendered as a narrow
        // column pinned to the top-left, with the KPI tiles squeezed until
        // their values clipped - worse the shorter the text.
        DashboardPanel pagesPanel;
        pagesPanel.resize(900, 700);
        pagesPanel.show();
        QApplication::processEvents();
        auto *stack = pagesPanel.findChild<QStackedWidget *>(
            QStringLiteral("ddViews"));
        auto *rail = pagesPanel.findChild<QListWidget *>(
            QStringLiteral("ddRail"));
        check(stack != nullptr && rail != nullptr,
              "the pages panel builds a rail and a stack");
        QStringList broken;
        if (stack != nullptr && rail != nullptr) {
            for (int row = 0; row < rail->count(); ++row) {
                rail->setCurrentRow(row);
                QApplication::processEvents();
                QWidget *page = stack->currentWidget();
                auto *scroll = page == nullptr
                    ? nullptr
                    : page->findChild<QScrollArea *>(
                          QStringLiteral("ddScroll"));
                if (scroll == nullptr || scroll->widget() == nullptr) {
                    broken.append(rail->item(row)->text()
                                  + QStringLiteral(": no scroll"));
                    continue;
                }
                if (scroll->widget()->width() + 4 < scroll->viewport()->width()) {
                    broken.append(QStringLiteral("%1: %2 of %3 px")
                                      .arg(rail->item(row)->text())
                                      .arg(scroll->widget()->width())
                                      .arg(scroll->viewport()->width()));
                }
            }
        }
        if (!broken.isEmpty()) {
            std::printf("   pages that do not fill their viewport: %s\n",
                        qPrintable(broken.join(QStringLiteral(", "))));
        }
        check(broken.isEmpty(),
              "every page fills its viewport through a scroll area");
        pagesPanel.hide();
    }

    {
        // M75: the Alerts page carries authored silence windows and the
        // monitor threshold bands ride the CPU charts.
        auto *silenceTarget =
            hud.findChild<QComboBox *>(QStringLiteral("ddSilenceTarget"));
        auto *silenceMinutes =
            hud.findChild<QSpinBox *>(QStringLiteral("ddSilenceMinutes"));
        auto *silenceAdd =
            hud.findChild<QPushButton *>(QStringLiteral("ddSilenceAdd"));
        auto *silenceExpire =
            hud.findChild<QPushButton *>(QStringLiteral("ddSilenceExpire"));
        auto *silenceSummary =
            hud.findChild<QLabel *>(QStringLiteral("ddSilenceSummary"));
        auto *silenceList =
            hud.findChild<QLabel *>(QStringLiteral("ddSilenceList"));
        check(silenceTarget != nullptr && silenceMinutes != nullptr
                  && silenceAdd != nullptr && silenceExpire != nullptr
                  && silenceSummary != nullptr && silenceList != nullptr,
              "panel builds the silences controls and card lines");

        QList<AlertRule> monitorRules = defaultAlertRules();
        for (AlertRule &rule : monitorRules) {
            if (rule.id == QStringLiteral("app_cpu")) {
                rule.threshold = 63.0;
            }
        }
        panel->setMonitors(monitorRules);
        check(silenceTarget->count() == monitorRules.size()
                  && silenceTarget->findText(QStringLiteral("host_cpu")) >= 0
                  && silenceTarget->findText(QStringLiteral("slo_burn")) >= 0,
              "panel silence picker lists every editable monitor");

        {
            // The SLO burn rule is editable like any other monitor, and its
            // editor keeps a fraction (a burn rate is not a percentage).
            QDoubleSpinBox *burn =
                panel->findChild<QDoubleSpinBox *>(
                    QStringLiteral("ddMonitorSpin_slo_burn"));
            check(burn != nullptr && burn->decimals() == 1
                      && burn->maximum() == 1000.0,
                  "the slo burn monitor has an editor with burn-rate bounds");
        }

        bool banded = false;
        for (TimeseriesChart *chart :
             hud.findChildren<TimeseriesChart *>()) {
            for (const ChartBand &band : chart->bands()) {
                if (band.value == 63.0) {
                    banded = true;
                }
            }
        }
        check(banded, "monitor threshold reaches the cpu chart as a band");

        bool tempBanded = false;
        bool batteryRule = false;
        for (const AlertRule &rule : monitorRules) {
            if (rule.id == QStringLiteral("battery_low")) {
                batteryRule = !rule.above && rule.threshold == 20.0;
            }
        }
        for (TimeseriesChart *chart :
             hud.findChildren<TimeseriesChart *>()) {
            for (const ChartBand &band : chart->bands()) {
                if (band.value == 85.0 && band.above
                    && band.label.contains(QStringLiteral("Warning"))) {
                    tempBanded = true;
                }
            }
        }
        check(tempBanded && batteryRule,
              "host_temp bands the temperature chart and battery_low fires "
              "below its threshold");

        QStringList requested;
        int requestedMinutes = 0;
        QStringList expired;
        QObject::connect(panel, &DashboardPanel::silenceRequested,
                         [&requested, &requestedMinutes](const QString &id,
                                                        int minutes) {
                             requested.append(id);
                             requestedMinutes = minutes;
                         });
        QObject::connect(panel, &DashboardPanel::silenceExpireRequested,
                         [&expired](const QString &id) { expired.append(id); });
        silenceTarget->setCurrentIndex(
            silenceTarget->findText(QStringLiteral("host_cpu")));
        silenceMinutes->setValue(45);
        silenceAdd->click();
        check(requested == QStringList{QStringLiteral("host_cpu")}
                  && requestedMinutes == 45,
              "SNOOZE asks the owner for a 45 minute host_cpu window");
        silenceExpire->click();
        check(expired == QStringList{QStringLiteral("host_cpu")},
              "EXPIRE asks the owner to close that window");

        const qint64 silenceNow = QDateTime::currentMSecsSinceEpoch();
        SilenceRule rule;
        rule.matcher = QStringLiteral("host_cpu");
        rule.startsAtMs = silenceNow - 1000;
        rule.endsAtMs = silenceNow + 600000;
        rule.author = QStringLiteral("ops");
        rule.comment = QStringLiteral("snoozed");
        panel->setSilences({rule});
        // A countdown, not an exact minute: the fixture ends ten minutes out
        // and the panel reads the clock again a few milliseconds later, so
        // "10m left" tips to "9m left" depending on where the read lands
        // (this failed a release build while the matrix was green). The exact
        // arithmetic is asserted on formatSilenceRemaining() with fixed input.
        check(silenceSummary->text().contains(QStringLiteral("1 active"))
                  && silenceList->text().contains(QStringLiteral("host_cpu"))
                  && silenceList->text().contains(QStringLiteral("m left")),
              "panel renders an authored silence with its remaining time");

        Alert silencedAlert;
        silencedAlert.id = QStringLiteral("host_cpu");
        silencedAlert.title = QStringLiteral("Host CPU high");
        silencedAlert.severity = QStringLiteral("high");
        silencedAlert.detail = QStringLiteral("93%");
        panel->setAlerts({silencedAlert});
        auto *albums =
            hud.findChild<QLabel *>(QStringLiteral("ddAlerts"));
        check(albums != nullptr
                  && albums->text().contains(QStringLiteral("[silenced")),
              "a silenced monitor keeps its breach row but notes the window");

        panel->setSilences({});
        check(silenceSummary->text().contains(QStringLiteral("none"))
                  && !silenceList->text().contains(QStringLiteral("host_cpu")),
              "an empty silence list says so instead of staying blank");
    }

    {
        // M75: HEALTHY ONLY keeps breaching rows plus their ancestors.
        auto *healthy =
            hud.findChild<QCheckBox *>(QStringLiteral("ddProcHealthy"));
        auto *filterNote =
            hud.findChild<QLabel *>(QStringLiteral("ddProcFilterNote"));
        auto *tree = hud.findChild<QTreeWidget *>(QStringLiteral("ddProcs"));
        check(healthy != nullptr && filterNote != nullptr && tree != nullptr,
              "the process page offers the HEALTHY ONLY filter");

        DisplaySnapshot filterSnapshot;
        filterSnapshot.hostAvailable = true;
        ProcessRow root;
        root.pid = 10;
        root.depth = 0;
        root.cpuPercent = 4.0;
        root.rssKb = 512.0 * 1024.0;
        root.name = QStringLiteral("root-app");
        root.memory = QStringLiteral("512 MB");
        ProcessRow busy;
        busy.pid = 11;
        busy.depth = 1;
        busy.cpuPercent = 96.0;
        busy.rssKb = 1024.0 * 1024.0;
        busy.name = QStringLiteral("busy-child");
        busy.memory = QStringLiteral("1.0 GB");
        ProcessRow quiet;
        quiet.pid = 12;
        quiet.depth = 1;
        quiet.cpuPercent = 1.0;
        quiet.rssKb = 64.0 * 1024.0;
        quiet.name = QStringLiteral("quiet-child");
        quiet.memory = QStringLiteral("64 MB");
        filterSnapshot.processes = {root, busy, quiet};
        hud.setSnapshot(filterSnapshot);
        check(tree->topLevelItemCount() == 1
                  && tree->topLevelItem(0)->childCount() == 2,
              "the unfiltered tree keeps every row");

        healthy->setChecked(true);
        check(tree->topLevelItemCount() == 1
                  && tree->topLevelItem(0)->childCount() == 1
                  && tree->topLevelItem(0)->child(0)->text(0)
                         == QStringLiteral("busy-child"),
              "HEALTHY ONLY hides healthy rows and keeps the breaching child");
        check(filterNote->text().contains(QStringLiteral("1 of 3 rows hidden")),
              "the filter states how many rows it hid");

        healthy->setChecked(false);
        check(tree->topLevelItem(0)->childCount() == 2
                  && filterNote->text().isEmpty(),
              "clearing the filter restores the full tree and the note");

        hud.setSnapshot(withProcs);
    }

    {
        // M75: a live silence mutes the outbound paths (incident creation
        // here) while the monitor keeps evaluating.
        QTemporaryDir silenceDir;
        const QByteArray previousConfig =
            qgetenv("CROWSNEST_CONFIG");
        qputenv("CROWSNEST_CONFIG",
                silenceDir.filePath(QStringLiteral("config.ini")).toUtf8());
        auto openIncidents = [&hud]() {
            auto *label =
                hud.findChild<QLabel *>(QStringLiteral("ddIncidents"));
            return label == nullptr
                ? -1
                : int(label->text().count(QLatin1String("OPEN")));
        };
        const int baseOpen = openIncidents();
        hud.addSilence(QStringLiteral("app_cpu"), 10);

        auto *silenceSummary =
            hud.findChild<QLabel *>(QStringLiteral("ddSilenceSummary"));
        check(silenceSummary != nullptr
                  && silenceSummary->text().contains(QStringLiteral("1 active")),
              "a snooze from the page reaches the silences card");

        DisplaySnapshot hot = withProcs;
        hot.cpuPercent = 99.0;
        hot.cpuValid = true;
        for (int i = 0; i < 4; ++i) {
            hud.setSnapshot(hot);
        }
        check(openIncidents() == baseOpen,
              "a silenced monitor opens no incident");

        hud.expireSilence(QStringLiteral("app_cpu"));
        hud.setSnapshot(withProcs);
        for (int i = 0; i < 4; ++i) {
            hud.setSnapshot(hot);
        }
        check(openIncidents() == baseOpen + 1,
              "the same monitor opens an incident once the window is closed");

        const QString written = silenceDir.filePath(
            QStringLiteral("config.ini"));
        QFile silenceFile(written);
        const bool saved = silenceFile.open(QIODevice::ReadOnly);
        const QString savedText = saved
            ? QString::fromUtf8(silenceFile.readAll()) : QString();
        check(savedText.contains(QStringLiteral("app_cpu_until")),
              "an authored silence persists to the config file");
        if (previousConfig.isEmpty()) {
            qunsetenv("CROWSNEST_CONFIG");
        } else {
            qputenv("CROWSNEST_CONFIG", previousConfig);
        }
        hud.setSnapshot(withProcs);
    }

    {
        // The thresholds loaded from [alerts] must reach the engine, not just
        // the editors: a restart used to quietly revert every persisted
        // monitor to its built-in default.
        auto alertsText = [&hud]() {
            auto *label = hud.findChild<QLabel *>(QStringLiteral("ddAlerts"));
            return label == nullptr ? QString() : label->text();
        };
        QList<AlertRule> tuned = defaultAlertRules();
        for (AlertRule &rule : tuned) {
            if (rule.id == QStringLiteral("app_cpu")) {
                rule.threshold = 5.0;
                rule.sustained = 1;
            }
        }
        hud.setMonitors(tuned);
        DisplaySnapshot warm = withProcs;
        warm.cpuPercent = 12.0;
        warm.cpuValid = true;
        hud.setSnapshot(warm);
        hud.setSnapshot(warm);
        check(alertsText().contains(QStringLiteral("Focused app CPU high")),
              "monitor thresholds passed to the HUD reach the alert engine");
        hud.setMonitors(defaultAlertRules());
        for (int i = 0; i < 3; ++i) {
            hud.setSnapshot(withProcs);
        }
        check(!alertsText().contains(QStringLiteral("Focused app CPU high")),
              "restoring the default monitors clears the tuned breach");
    }

    auto *focusDetail = hud.findChild<QLabel *>(QStringLiteral("ddFocusDetail"));
    check(focusDetail != nullptr
              && focusDetail->text().contains(QStringLiteral("ctx sw")),
          "panel shows focused process detail");
    const bool perProcNet = systemBackend().capabilities().perProcessNet;
    check(focusDetail != nullptr
              && (perProcNet
                      ? focusDetail->text().contains(
                            QStringLiteral("net tcp  2 KB/s down / 512 B/s up"))
                      : focusDetail->text().contains(
                            QStringLiteral("net tcp  per-process sockets"))),
          "panel focus detail carries the app tcp rate");
    auto *openFiles = hud.findChild<QLabel *>(QStringLiteral("ddOpenFiles"));
    check(openFiles != nullptr
              && openFiles->text().contains(QStringLiteral("socket:[999]")),
          "panel shows open files");

    auto *dashNet = hud.findChild<QLabel *>(QStringLiteral("ddNet"));
    check(dashNet != nullptr
              && dashNet->text().contains(QStringLiteral("ESTABLISHED")),
          "panel shows network connection");

    auto *dashListen = hud.findChild<QLabel *>(QStringLiteral("ddListen"));
    check(dashListen != nullptr
              && dashListen->text().contains(QStringLiteral("0.0.0.0:631")),
          "panel shows listening endpoints");
    auto *dashStates = hud.findChild<QLabel *>(QStringLiteral("ddStates"));
    check(dashStates != nullptr
              && dashStates->text().contains(QStringLiteral("ESTABLISHED")),
          "panel shows socket states");
    auto *dashIfaces = hud.findChild<QLabel *>(QStringLiteral("ddIfaces"));
    check(dashIfaces != nullptr
              && dashIfaces->text().contains(QStringLiteral("eth0")),
          "panel shows interfaces");

    auto *netNote = hud.findChild<QLabel *>(QStringLiteral("ddProcNetNote"));
    auto *talkers = hud.findChild<QLabel *>(QStringLiteral("ddTalkers"));
    auto *talkerSummary =
        hud.findChild<QLabel *>(QStringLiteral("ddTalkerSummary"));
    if (perProcNet) {
        check(netNote != nullptr
                  && netNote->text().contains(QStringLiteral("11 tracked"))
                  && netNote->text().contains(
                      QStringLiteral("35 other users")),
              "panel states tcp attribution honesty");
        check(talkers != nullptr
                  && talkers->text().contains(QStringLiteral("alpha"))
                  && talkers->text().contains(QStringLiteral("rx 2 KB/s"))
                  && talkers->text().contains(QStringLiteral(":8080")),
              "panel lists top talkers with their ports");
        check(talkerSummary != nullptr
                  && talkerSummary->text().contains(
                      QStringLiteral("tcp sockets")),
              "panel talker card carries the socket summary");
        auto *conns =
            hud.findChild<QTreeWidget *>(QStringLiteral("ddProcConns"));
        auto *connsNote =
            hud.findChild<QLabel *>(QStringLiteral("ddProcConnsNote"));
        check(conns != nullptr && conns->topLevelItemCount() == 2
                  && conns->topLevelItem(0)->text(0)
                         == QStringLiteral("alpha")
                  && conns->topLevelItem(0)->text(3)
                         == QStringLiteral("1.2.3.4:443")
                  && conns->topLevelItem(0)->text(5) == QStringLiteral("3")
                  && conns->topLevelItem(1)->text(0)
                         == QStringLiteral("nginx")
                  && conns->topLevelItem(1)->text(4)
                         == QStringLiteral("LISTEN"),
              "panel lists which process talks to which endpoint");
        check(connsNote != nullptr
                  && connsNote->text().contains(QStringLiteral("2 grouped"))
                  && connsNote->text().contains(
                      QStringLiteral("35 socket(s) belong to other users")),
              "panel connections note states coverage and its limit");
    } else {
        check(netNote != nullptr
                  && netNote->text().contains(
                      QStringLiteral("per-process sockets are Linux-only")),
              "panel gates the net columns on this OS");
        check(talkers != nullptr
                  && talkers->text().contains(
                      QStringLiteral("per-process socket accounting is Linux-only")),
              "panel talker card is gated instead of empty");
        check(talkerSummary != nullptr
                  && talkerSummary->text().contains(
                      QStringLiteral("per-process socket accounting is Linux-only")),
              "panel talker summary is gated instead of empty");
    }

    auto *dashDeps = hud.findChild<QLabel *>(QStringLiteral("ddDeps"));
    check(dashDeps != nullptr
              && dashDeps->text().contains(QStringLiteral("libc.so.6")),
          "panel shows shared libraries");

    auto *dashEndpoints = hud.findChild<QLabel *>(QStringLiteral("ddEndpoints"));
    check(dashEndpoints != nullptr
              && dashEndpoints->text().contains(QStringLiteral("0.0.0.0:5432")),
          "panel shows endpoints with exposure");
    auto *dashInstr =
        hud.findChild<QLabel *>(QStringLiteral("ddInstrumentation"));
    check(dashInstr != nullptr
              && dashInstr->text().contains(QStringLiteral("datadog")),
          "panel shows instrumentation agents");
    auto *dashDatabases = hud.findChild<QLabel *>(QStringLiteral("ddDatabases"));
    check(dashDatabases != nullptr
              && dashDatabases->text().contains(QStringLiteral("postgres")),
          "panel shows databases");

    ServicesSnapshot services;
    services.available = true;
    services.runningCount = 2;
    services.failedCount = 1;
    UnitRow unit;
    unit.name = QStringLiteral("db.service");
    unit.active = QStringLiteral("failed");
    unit.sub = QStringLiteral("failed");
    services.units = {unit};
    ServiceChange svcChange;
    svcChange.unit = QStringLiteral("db.service");
    svcChange.summary = QStringLiteral("appeared (active/running)");
    services.changes = {svcChange};
    hud.setServicesSnapshot(services);
    auto *svcSummary =
        hud.findChild<QLabel *>(QStringLiteral("ddServicesSummary"));
    check(svcSummary != nullptr
              && svcSummary->text().contains(QStringLiteral("1 failed")),
          "panel shows services summary");
    auto *svcList = hud.findChild<QLabel *>(QStringLiteral("ddServices"));
    check(svcList != nullptr
              && svcList->text().contains(QStringLiteral("db.service")),
          "panel lists failed service");

    JournalSnapshot journal;
    journal.available = true;
    JournalEntry je;
    je.timestampUsec = 1791907430214266LL;
    je.priority = 3;
    je.comm = QStringLiteral("nginx");
    je.message = QStringLiteral("boom");
    journal.entries = {je};
    journal.errorCount = 1;
    ErrorGroup group;
    group.comm = QStringLiteral("nginx");
    group.sample = QStringLiteral("boom");
    group.count = 3;
    journal.errorGroups = {group};
    hud.setJournalSnapshot(journal);
    auto *logsSummary =
        hud.findChild<QLabel *>(QStringLiteral("ddLogsSummary"));
    check(logsSummary != nullptr
              && logsSummary->text().contains(QStringLiteral("1 errors")),
          "panel shows journal summary");
    auto *errors = hud.findChild<QLabel *>(QStringLiteral("ddErrors"));
    check(errors != nullptr && errors->text().contains(QStringLiteral("boom"))
              && errors->text().contains(QStringLiteral("x3")),
          "panel shows grouped errors");

    auto *svcChanges =
        hud.findChild<QLabel *>(QStringLiteral("ddServicesChanges"));
    check(svcChanges != nullptr
              && svcChanges->text().contains(QStringLiteral("db.service")),
          "panel shows service changes");

    auto *dashCgroup = hud.findChild<QLabel *>(QStringLiteral("ddCgroup"));
    check(dashCgroup != nullptr
              && dashCgroup->text().contains(QStringLiteral("512 MB")),
          "panel shows container memory limit");

    auto *hostCpu = hud.findChild<QLabel *>(QStringLiteral("ddHostCpu"));
    auto *hostLoad = hud.findChild<QLabel *>(QStringLiteral("ddHostLoad"));
    check(hostCpu != nullptr && hostCpu->text() == QStringLiteral("23%"),
          "panel shows host cpu");
    check(hostLoad != nullptr && hostLoad->text() == QStringLiteral("0.42"),
          "panel shows host load");

    // The tree is rebuilt every second; a user collapse must survive that.
    if (dashProcs != nullptr && dashProcs->topLevelItem(0) != nullptr) {
        dashProcs->topLevelItem(0)->setExpanded(false);
        hud.setSnapshot(withProcs);
        check(!dashProcs->topLevelItem(0)->isExpanded(),
              "collapsed process stays collapsed across refresh");
        dashProcs->topLevelItem(0)->setExpanded(true);
        hud.setSnapshot(withProcs);
        check(dashProcs->topLevelItem(0)->isExpanded(),
              "expanded process stays expanded across refresh");
    }

    DockerSnapshot dockerSnap;
    dockerSnap.state = DockerState::Ok;
    dockerSnap.runningCount = 1;
    dockerSnap.issueCount = 1;
    hud.setDockerSnapshot(dockerSnap);
    KubeSnapshot kubeSnap;
    kubeSnap.state = KubeState::Ok;
    kubeSnap.totalPods = 3;
    kubeSnap.issueCount = 2;
    KubePod kp;
    kp.ns = QStringLiteral("default");
    kp.name = QStringLiteral("web-1");
    kp.phase = QStringLiteral("Running");
    kp.restarts = 7;
    kubeSnap.pods = {kp};
    KubeDeployment kd;
    kd.ns = QStringLiteral("default");
    kd.name = QStringLiteral("nginx");
    kd.desired = 3;
    kd.available = 1;
    kubeSnap.deployments = {kd};
    KubeEvent ke;
    ke.ns = QStringLiteral("default");
    ke.involvedName = QStringLiteral("web-1");
    ke.type = QStringLiteral("Warning");
    ke.reason = QStringLiteral("BackOff");
    ke.message = QStringLiteral("Back-off restarting");
    ke.count = 4;
    kubeSnap.events = {ke};
    KubeDiagnosis diag;
    diag.ns = QStringLiteral("default");
    diag.pod = QStringLiteral("web-1");
    diag.severity = QStringLiteral("critical");
    diag.title = QStringLiteral("crash loop");
    diag.detail = QStringLiteral("container exits repeatedly");
    kubeSnap.diagnoses = {diag};
    KubeChange change;
    change.atMs = 1791907430214LL;
    change.ns = QStringLiteral("default");
    change.object = QStringLiteral("nginx");
    change.kind = QStringLiteral("Deployment");
    change.summary = QStringLiteral("rollout (gen 2)");
    kubeSnap.timeline = {change};
    hud.setKubeSnapshot(kubeSnap);
    auto *dashDocker = hud.findChild<QLabel *>(QStringLiteral("ddDocker"));
    auto *dashKubeSummary =
        hud.findChild<QLabel *>(QStringLiteral("ddKubeSummary"));
    auto *dashKubePods =
        hud.findChild<QTreeWidget *>(QStringLiteral("ddKubePods"));
    auto *dashKubeEvents =
        hud.findChild<QLabel *>(QStringLiteral("ddKubeEvents"));
    check(dashDocker != nullptr
              && dashDocker->text().contains(QStringLiteral("docker:")),
          "panel shows docker");
    check(dashKubeSummary != nullptr && dashKubePods != nullptr
              && dashKubePods->topLevelItemCount() == 1
              && dashKubePods->topLevelItem(0)->text(0) == QStringLiteral("web-1"),
          "panel lists kubernetes pod");
    check(dashKubeEvents != nullptr
              && dashKubeEvents->text().contains(QStringLiteral("Back-off")),
          "panel lists warning events");
    auto *dashKubeDiagnosis =
        hud.findChild<QLabel *>(QStringLiteral("ddKubeDiagnosis"));
    check(dashKubeDiagnosis != nullptr
              && dashKubeDiagnosis->text().contains(QStringLiteral("crash loop")),
          "panel shows pod diagnosis");
    auto *dashKubeTimeline =
        hud.findChild<QLabel *>(QStringLiteral("ddKubeTimeline"));
    check(dashKubeTimeline != nullptr
              && dashKubeTimeline->text().contains(QStringLiteral("rollout")),
          "panel shows change timeline");


    {
        // M81 Cost page: a priced cluster fills the tiles, the allocation
        // split, the right-sizing card, the history line and the share
        // tables; an unreachable cluster states the gate instead.
        KubeSnapshot cost = kubeSnap;
        cost.costMonthly = 1336.40;
        cost.costPods = 9;
        cost.costMissingRequests = 1;
        cost.costCpuPerCoreHour = 0.031611;
        cost.costMemPerGbHour = 0.004237;
        cost.costCpuMonthly = 980.0;
        cost.costMemMonthly = 356.4;
        cost.costCpuEfficiency = 0.42;
        cost.costMemEfficiency = 0.81;
        cost.costWastedMonthly = 412.35;
        cost.costEfficiencyPods = 7;
        cost.costByNamespace = {qMakePair(QStringLiteral("prod"), 1100.0),
                                qMakePair(QStringLiteral("dev"), 236.4)};
        cost.costTopWorkloads = {
            qMakePair(QStringLiteral("prod/api-7f9c"), 812.0),
            qMakePair(QStringLiteral("prod/web-5f8d"), 288.0)};
        {
            // M89: one over-requested pod and one under-provisioned pod, as
            // computePodRightSizing would report them.
            PodRightSizing shrink;
            shrink.ns = QStringLiteral("prod");
            shrink.pod = QStringLiteral("api-7f9c");
            shrink.cpuRequestCores = 2.0;
            shrink.cpuUsageCores = 0.25;
            shrink.suggestedCpuCores = 0.30;
            shrink.memRequestBytes = 4.0 * 1024.0 * 1024.0 * 1024.0;
            shrink.memUsageBytes = 0.5 * 1024.0 * 1024.0 * 1024.0;
            shrink.suggestedMemBytes = 0.6 * 1024.0 * 1024.0 * 1024.0;
            shrink.hasCpu = true;
            shrink.hasMem = true;
            shrink.monthlySavings = 49.75;
            PodRightSizing raise;
            raise.ns = QStringLiteral("prod");
            raise.pod = QStringLiteral("web-5f8d");
            raise.cpuRequestCores = 0.50;
            raise.cpuUsageCores = 0.90;
            raise.suggestedCpuCores = 1.08;
            raise.hasCpu = true;
            raise.underCpu = true;
            cost.costRightSizing = {shrink, raise};
            cost.costRightSizingPods = 2;
            cost.costRightSizingSavings = 49.75;
        }
        hud.setKubeSnapshot(cost);

        auto *tileMonthly =
            hud.findChild<QLabel *>(QStringLiteral("ddCostTileMonthly"));
        auto *tileHourly =
            hud.findChild<QLabel *>(QStringLiteral("ddCostTileHourly"));
        auto *tileCpuEff =
            hud.findChild<QLabel *>(QStringLiteral("ddCostTileCpuEff"));
        auto *tileMemEff =
            hud.findChild<QLabel *>(QStringLiteral("ddCostTileMemEff"));
        auto *costSummary =
            hud.findChild<QLabel *>(QStringLiteral("ddCostSummary"));
        auto *costWarnings =
            hud.findChild<QLabel *>(QStringLiteral("ddCostWarnings"));
        auto *costNamespaces =
            hud.findChild<QTreeWidget *>(QStringLiteral("ddCostNamespaces"));
        auto *costWorkloads =
            hud.findChild<QTreeWidget *>(QStringLiteral("ddCostWorkloads"));
        auto *costChart =
            hud.findChild<TimeseriesChart *>(QStringLiteral("ddCostChart"));

        check(tileMonthly != nullptr
                  && tileMonthly->text() == QStringLiteral("$1.3K"),
              "cost: monthly tile renders compact money");
        check(tileHourly != nullptr
                  && tileHourly->text() == QStringLiteral("$1.83"),
              "cost: hourly tile divides by the month length");
        check(tileCpuEff != nullptr
                  && tileCpuEff->text() == QStringLiteral("42.0%")
                  && tileCpuEff->styleSheet().contains(QStringLiteral("#c9a24a")),
              "cost: cpu efficiency warns below 60%");
        check(tileMemEff != nullptr
                  && tileMemEff->text() == QStringLiteral("81.0%")
                  && tileMemEff->styleSheet().contains(QStringLiteral("#4fae7d")),
              "cost: ram efficiency reads healthy");
        check(costSummary != nullptr
                  && costSummary->text().contains(QStringLiteral("$980.00"))
                  && costSummary->text().contains(QStringLiteral("73.3%"))
                  && costSummary->text().contains(QStringLiteral("/core-hr")),
              "cost: allocation card splits cpu and ram pricing");
        check(costSummary->text().contains(QStringLiteral("9 pod(s)"))
                  && costSummary->text().contains(QStringLiteral("2 namespace(s)")),
              "cost: allocation card states the priced inventory");
        check(costSummary->text().contains(
                  QStringLiteral("1 container(s) declare no cpu/memory request")),
              "cost: allocation card warns about missing requests");
        check(costWarnings != nullptr
                  && costWarnings->text().contains(QStringLiteral("42.0%"))
                  && costWarnings->text().contains(QStringLiteral("$412.35"))
                  && costWarnings->text().contains(QStringLiteral("buffer 1.2")),
              "cost: right-sizing card states efficiency, waste and advice");
        check(costNamespaces != nullptr
                  && costNamespaces->topLevelItemCount() == 2
                  && costNamespaces->topLevelItem(0)->text(0)
                         == QStringLiteral("prod")
                  && costNamespaces->topLevelItem(0)->text(2)
                         == QStringLiteral("82.3%"),
              "cost: namespace table carries each share");
        check(costWorkloads != nullptr
                  && costWorkloads->topLevelItemCount() == 2
                  && costWorkloads->topLevelItem(0)->text(1)
                         == QStringLiteral("$812.00"),
              "cost: workload table formats money");
        check(costChart != nullptr && costChart->sampleCount() >= 1,
              "cost: the estimate history is charted");
        auto *costRightSizing =
            hud.findChild<QTreeWidget *>(QStringLiteral("ddCostRightSizing"));
        check(costRightSizing != nullptr
                  && costRightSizing->topLevelItemCount() == 2,
              "M89: the cost page lists a row per measured pod");
        check(costRightSizing != nullptr
                  && costRightSizing->topLevelItem(0)->text(0)
                         == QStringLiteral("prod/api-7f9c")
                  && costRightSizing->topLevelItem(0)->text(1)
                         .contains(QStringLiteral("cpu 2.00 -> 0.30 cores"))
                  && costRightSizing->topLevelItem(0)->text(2)
                         == QStringLiteral("$49.75"),
              "M89: the suggestion reads request -> usage x buffer, priced");
        check(costRightSizing != nullptr
                  && costRightSizing->topLevelItem(1)->text(1)
                         .contains(QStringLiteral("under-provisioned"))
                  && costRightSizing->topLevelItem(1)->text(2)
                         == QStringLiteral("--"),
              "M89: an under-provisioned pod shows a raise, no money");
        check(costWarnings != nullptr
                  && costWarnings->text().contains(
                      QStringLiteral("2 of 2 pod(s) measured")),
              "M89: the right-sizing card counts what was measured");

        KubeSnapshot noCost;
        noCost.state = KubeState::NotConfigured;
        hud.setKubeSnapshot(noCost);
        check(tileMonthly->text() == QStringLiteral("--")
                  && tileCpuEff->text() == QStringLiteral("--"),
              "cost: no cluster leaves the tiles at --");
        check(costSummary->text().contains(QStringLiteral("k8s: not configured")),
              "cost: the allocation card states the gate");
        check(costNamespaces->topLevelItemCount() == 0,
              "cost: the gate leaves the tables empty");
        hud.setKubeSnapshot(cost);
    }

    // --- appearance: accent, curated backdrop, collapsed opacity ------------
    {
        const QString before = ui_theme::accent();
        OverlayConfig look;
        look.opacity = 65;
        look.wallpaper = QStringLiteral("ember");
        hud.setAppearance(QStringLiteral("#b8813f"), look, QString());
        check(ui_theme::accent() == QStringLiteral("#b8813f"),
              "appearance: the accent reaches the theme");
        check(qAbs(hud.windowOpacity() - 0.65) < 0.01,
              "appearance: the collapsed strip takes the configured opacity");
        check(hud.findChild<QLabel *>(QStringLiteral("ddAccentSwatch")) != nullptr
                  && hud.findChild<QSlider *>(QStringLiteral("ddOpacitySlider"))
                         != nullptr,
              "appearance: the settings card carries the controls");
        int swatches = 0;
        for (QToolButton *tile : hud.findChildren<QToolButton *>()) {
            if (tile->objectName() == QStringLiteral("ddSwatch")) {
                ++swatches;
            }
        }
        check(swatches == wallpaperPresets().size(),
              "appearance: one swatch per curated backdrop");
        // A file path from an older config must collapse to the plain surface
        // rather than attempting a load that cannot be guaranteed legible.
        OverlayConfig legacy;
        legacy.opacity = 100;
        legacy.wallpaper = QStringLiteral("/home/me/wallpaper.jpg");
        hud.setAppearance(before, legacy, QString());
        check(qAbs(hud.windowOpacity() - 1.0) < 0.01,
              "appearance: 100% opacity is fully solid again");

        // Regression: the console is built on the first MORE. Its opacity
        // slider used to be created with the panel's 100% default while the
        // collapsed strip already honoured the configured 50%, so opening
        // Settings after a collapse showed the wrong value.
        {
            HudWindow lazy;
            OverlayConfig configured;
            configured.opacity = 50;
            configured.wallpaper = QStringLiteral("ember");
            lazy.setAppearance(QStringLiteral("#4a86c4"), configured, QString());
            auto *more = lazy.findChild<QPushButton *>(
                QStringLiteral("moreButton"));
            check(more != nullptr, "appearance: the collapsed MORE exists");
            if (more != nullptr) {
                more->click();
                QApplication::processEvents();
            }
            auto *slider = lazy.findChild<QSlider *>(
                QStringLiteral("ddOpacitySlider"));
            auto *value = lazy.findChild<QLabel *>(
                QStringLiteral("ddOpacityValue"));
            check(slider != nullptr && slider->value() == 50,
                  "appearance: the lazily built console keeps the configured "
                  "opacity");
            check(value != nullptr && value->text() == QStringLiteral("50%"),
                  "appearance: the opacity label matches the configured value");
        }

        // Dragging the opacity slider must stay on the cheap path: one window
        // property per step, no full appearance change (that re-emitted every
        // step is what made the slider crawl - it rebuilt the console
        // stylesheet and synced the ini on each pixel).
        {
            auto *panel = hud.findChild<DashboardPanel *>();
            auto *slider =
                hud.findChild<QSlider *>(QStringLiteral("ddOpacitySlider"));
            int appearanceEmissions = 0;
            // Disconnected before this scope ends: the receiver captures a
            // stack counter, and any later appearance change in this test -
            // a preset click, a colour pick - would write into dead storage.
            // ASan called it a stack-use-after-scope, and without ASan it
            // corrupted the stack and segfaulted the run at exit.
            const QMetaObject::Connection emissionsConnection =
                panel != nullptr
                    ? QObject::connect(panel,
                                       &DashboardPanel::appearanceChanged, panel,
                                       [&appearanceEmissions](
                                           const QString &, int,
                                           const QString &) {
                                           ++appearanceEmissions;
                                       })
                    : QMetaObject::Connection();
            if (slider != nullptr) {
                for (int value = 40; value <= 100; value += 4) {
                    slider->setValue(value);
                }
            }
            QObject::disconnect(emissionsConnection);
            check(slider != nullptr, "appearance: the opacity slider exists");
            check(appearanceEmissions == 0,
                  "appearance: a drag does not re-emit the full appearance "
                  "change");
            check(slider != nullptr
                      && qAbs(hud.windowOpacity() - 100.0 / 100.0) < 0.01,
                  "appearance: the drag still reaches the window");

            // ... and the debounce still persists the last value, just not
            // once per pixel.
            QTemporaryDir lookDir;
            const QString lookPath = lookDir.filePath(QStringLiteral("hud.ini"));
            OverlayConfig savedLook = look;
            savedLook.opacity = 55;
            hud.setAppearance(ui_theme::accent(), savedLook, lookPath);
            if (slider != nullptr) {
                slider->setValue(72);
            }
            QElapsedTimer settle;
            settle.start();
            while (settle.elapsed() < 900) {
                QApplication::processEvents(QEventLoop::AllEvents, 10);
                QThread::msleep(10);
            }
            QString lookError;
            const Config reloadedLook = loadConfig(lookPath, &lookError);
            check(reloadedLook.overlay.opacity == 72,
                  "appearance: the drag's last value is written once, after "
                  "the debounce");
        }

        // A live accent change has to reach the section dots too: they are
        // painted with the accent at build time, not through the stylesheet.
        auto *panel = hud.findChild<DashboardPanel *>();
        QWidget *section = nullptr;
        for (QWidget *candidate : hud.findChildren<QWidget *>()) {
            if (candidate->property("accentBanner").toBool()) {
                section = candidate;
                break;
            }
        }
        QFrame *dot = section != nullptr
            ? section->findChild<QFrame *>(QStringLiteral("ddSectionDot"))
            : nullptr;
        if (panel != nullptr) {
            panel->applyTheme();
        }
        check(dot != nullptr, "appearance: accent section heads are marked");
        check(dot != nullptr
                  && dot->styleSheet().contains(ui_theme::accent(),
                                                Qt::CaseInsensitive),
              "appearance: a theme re-apply re-tints the accent section dot");
    }

    // --- Identity: one name and this machine's labels, saved and applied ---
    {
        QTemporaryDir idDir;
        const QByteArray previousConfig = qgetenv("CROWSNEST_CONFIG");
        const QString cfgPath = idDir.filePath(QStringLiteral("config.ini"));
        qputenv("CROWSNEST_CONFIG", cfgPath.toUtf8());
        auto *name = hud.findChild<QLineEdit *>(QStringLiteral("ddIdentityName"));
        auto *labels =
            hud.findChild<QLineEdit *>(QStringLiteral("ddIdentityLabels"));
        auto *save =
            hud.findChild<QPushButton *>(QStringLiteral("ddIdentitySave"));
        auto *status =
            hud.findChild<QLabel *>(QStringLiteral("ddIdentityStatus"));
        check(name != nullptr && labels != nullptr && save != nullptr
                  && status != nullptr,
              "identity: the card carries a name, labels and SAVE");
        if (name != nullptr && labels != nullptr && save != nullptr) {
            name->setText(QStringLiteral("hud-box"));
            labels->setText(QStringLiteral("role=web env=prod"));
            save->click();
            QApplication::processEvents();
            QString loadError;
            const Config reloaded = loadConfig(cfgPath, &loadError);
            QString selfLine;
            for (const QPair<QString, QString> &label : reloaded.fleet.labels) {
                if (label.first == QStringLiteral("self")) {
                    selfLine = label.second;
                }
            }
            check(loadError.isEmpty()
                      && reloaded.fleet.name == QStringLiteral("hud-box"),
                  "identity: the name is written to [fleet] name");
            check(selfLine == QStringLiteral("role=web env=prod"),
                  "identity: the labels are written to labels.self");
            check(reloaded.remote.name == QStringLiteral("hud-box"),
                  "identity: the relay name follows the same field");
            check(status->text().contains(QStringLiteral("saved")),
                  "identity: a save is acknowledged");

            labels->setText(QStringLiteral("role web"));
            save->click();
            QApplication::processEvents();
            check(status->text().contains(QStringLiteral("not saved")),
                  "identity: a refused line says why");
            const Config after = loadConfig(cfgPath, &loadError);
            check(after.fleet.name == QStringLiteral("hud-box"),
                  "identity: a refusal does not wipe the saved identity");

            // Clearing the identity hands the row back to the hostname; later
            // fleet assertions in this suite must see the authored labels
            // again, not this block's override.
            name->clear();
            labels->clear();
            save->click();
            QApplication::processEvents();
        }
        qputenv("CROWSNEST_CONFIG", previousConfig);
    }

    // --- Processes: seven columns open, disk/threads/fds one press away ----
    {
        auto *procs =
            hud.findChild<QTreeWidget *>(QStringLiteral("ddProcs"));
        auto *columns =
            hud.findChild<QPushButton *>(QStringLiteral("ddProcColumns"));
        check(procs != nullptr && columns != nullptr,
              "processes: the table carries a column toggle");
        if (procs != nullptr && columns != nullptr) {
            check(procs->isColumnHidden(5) && procs->isColumnHidden(6)
                      && procs->isColumnHidden(7) && procs->isColumnHidden(8)
                      && !procs->isColumnHidden(2),
                  "processes: the low-priority columns start hidden");
            columns->click();
            QApplication::processEvents();
            check(!procs->isColumnHidden(5) && !procs->isColumnHidden(8),
                  "processes: MORE COLUMNS reveals disk, threads and fds");
            columns->click();
            QApplication::processEvents();
            check(procs->isColumnHidden(5),
                  "processes: the toggle folds them again");
        }
    }

    // --- My Board: pins chosen by the user, persisted and live --------------
    {
        QTemporaryDir boardDir;
        const QByteArray previousConfig = qgetenv("CROWSNEST_CONFIG");
        const QString cfgPath = boardDir.filePath(QStringLiteral("config.ini"));
        qputenv("CROWSNEST_CONFIG", cfgPath.toUtf8());
        auto *hint = hud.findChild<QLabel *>(QStringLiteral("ddBoardHint"));
        auto *combo =
            hud.findChild<QComboBox *>(QStringLiteral("ddBoardAdd"));
        auto *add =
            hud.findChild<QPushButton *>(QStringLiteral("ddBoardAddButton"));
        const auto presets =
            hud.findChildren<QPushButton *>(QStringLiteral("ddBoardPreset"));
        check(hint != nullptr && combo != nullptr && add != nullptr
                  && presets.size() == 3,
              "board: the card carries a hint, a picker and three presets");
        if (hint != nullptr && combo != nullptr && add != nullptr
            && !presets.isEmpty()) {
            presets.first()->click();
            QApplication::processEvents();
            check(hud.findChildren<QLabel *>(QStringLiteral("ddBoardValue"))
                          .size()
                      == 4,
                  "board: the HOST preset pins four widgets");
            DisplaySnapshot boardSnap;
            boardSnap.hostAvailable = true;
            boardSnap.hostCpuPercent = 33.3;
            boardSnap.hostMemAvailableKb = 15ull * 1024 * 1024;
            boardSnap.hostLoad1 = 1.5;
            boardSnap.disksAvailable = true;
            boardSnap.hostProcessCount = 42;
            DiskRow disk;
            disk.utilPercent = 7.0;
            boardSnap.disks.append(disk);
            hud.setSnapshot(boardSnap);
            QApplication::processEvents();
            QStringList texts;
            for (QLabel *value : hud.findChildren<QLabel *>(
                     QStringLiteral("ddBoardValue"))) {
                texts << value->text();
            }
            check(texts.contains(QStringLiteral("33.3%"))
                      && texts.contains(QStringLiteral("15.0 GB"))
                      && texts.contains(QStringLiteral("1.50")),
                  "board: the tiles follow the snapshot");
            hud.setSnapshot(boardSnap);
            QApplication::processEvents();
            const auto sparks = hud.findChildren<Sparkline *>(
                QStringLiteral("ddBoardSpark"));
            bool sparkHasSamples = false;
            for (Sparkline *spark : sparks) {
                sparkHasSamples = sparkHasSamples || spark->valueCount() > 0;
            }
            check(sparks.size() == 4 && sparkHasSamples,
                  "board: every pin carries a sparkline fed by the tick");
            const Config savedBoard = loadConfig(cfgPath, nullptr);
            check(savedBoard.boardWidgets.size() == 4,
                  "board: the pins are written to [board] widgets");
            // rebuildBoard deletes the old tiles with deleteLater (a slot must
            // not delete the button that emitted it), so the test flushes the
            // deferred deletes before counting.
            auto flushDeletes = []() {
                QCoreApplication::sendPostedEvents(nullptr,
                                                   QEvent::DeferredDelete);
                QApplication::processEvents();
            };
            const auto removes = hud.findChildren<QToolButton *>(
                QStringLiteral("ddBoardRemove"));
            if (!removes.isEmpty()) {
                removes.first()->click();
                flushDeletes();
            }
            check(hud.findChildren<QLabel *>(QStringLiteral("ddBoardValue"))
                          .size()
                      == 3,
                  "board: remove takes one widget off");
            combo->setCurrentIndex(0);
            add->click();
            flushDeletes();
            check(hud.findChildren<QLabel *>(QStringLiteral("ddBoardValue"))
                          .size()
                      == 4,
                  "board: ADD pins the picked widget");

            // Reorder: the first tile moves down one place and the saved order
            // follows; the first tile has no up arrow, the last no down arrow.
            const Config beforeMove = loadConfig(cfgPath, nullptr);
            const auto downs = hud.findChildren<QToolButton *>(
                QStringLiteral("ddBoardDown"));
            if (!downs.isEmpty()) {
                downs.first()->click();
                flushDeletes();
            }
            const Config afterMove = loadConfig(cfgPath, nullptr);
            check(beforeMove.boardWidgets.size() >= 2
                      && afterMove.boardWidgets.size()
                             == beforeMove.boardWidgets.size()
                      && afterMove.boardWidgets.at(0)
                             == beforeMove.boardWidgets.at(1)
                      && afterMove.boardWidgets.at(1)
                             == beforeMove.boardWidgets.at(0),
                  "board: a tile moves down and the order is saved");
        }
        qputenv("CROWSNEST_CONFIG", previousConfig);
    }

    {
        // The board is seeded from the config on the first open: the console
        // is built lazily, so the SettingsInfo that arrives before it must be
        // replayed into the board as it is created.
        HudWindow seeded;
        SettingsInfo info;
        info.boardWidgets = {QStringLiteral("host_cpu"),
                             QStringLiteral("host_mem")};
        seeded.setSettingsInfo(info);
        if (auto *more =
                seeded.findChild<QPushButton *>(QStringLiteral("moreButton"))) {
            more->click();
            QApplication::processEvents();
        }
        check(seeded.findChildren<QLabel *>(QStringLiteral("ddBoardValue"))
                      .size()
                  == 2,
              "board: SettingsInfo seeds the pins on first open");
    }

    // --- FIRST RUN: dismiss is remembered, SHOW AGAIN brings it back --------
    {
        QTemporaryDir onbDir;
        const QByteArray previousConfig = qgetenv("CROWSNEST_CONFIG");
        const QString cfgPath = onbDir.filePath(QStringLiteral("config.ini"));
        qputenv("CROWSNEST_CONFIG", cfgPath.toUtf8());
        auto *dismiss =
            hud.findChild<QPushButton *>(QStringLiteral("ddOnboardingDismiss"));
        auto *show =
            hud.findChild<QPushButton *>(QStringLiteral("ddOnboardingShow"));
        check(dismiss != nullptr && show != nullptr,
              "onboarding: the checklist can be dismissed and restored");
        if (dismiss != nullptr && show != nullptr) {
            QWidget *card = dismiss->parentWidget();
            dismiss->click();
            QApplication::processEvents();
            check(card != nullptr && card->isHidden(),
                  "onboarding: DISMISS hides the card");
            check(loadConfig(cfgPath, nullptr).onboardingHidden,
                  "onboarding: DISMISS writes [onboarding] hidden");
            show->click();
            QApplication::processEvents();
            check(card != nullptr && !card->isHidden(),
                  "onboarding: SHOW AGAIN restores the card");
            check(!loadConfig(cfgPath, nullptr).onboardingHidden,
                  "onboarding: SHOW AGAIN clears the flag");
        }
        qputenv("CROWSNEST_CONFIG", previousConfig);
    }

    // --- M90: the Kubernetes page names the context it is describing --------
    {
        KubeSnapshot ctx = kubeSnap;
        KubeContext dev;
        dev.name = QStringLiteral("dev");
        dev.cluster = QStringLiteral("dev");
        KubeContext prod;
        prod.name = QStringLiteral("prod");
        prod.cluster = QStringLiteral("prod");
        prod.current = true;
        ctx.contexts = {dev, prod};
        ctx.selectedContext = QStringLiteral("prod");
        hud.setKubeSnapshot(ctx);
        auto *contexts =
            hud.findChild<QLabel *>(QStringLiteral("ddKubeContexts"));
        check(contexts != nullptr
                  && contexts->text().contains(QStringLiteral("prod (current)"))
                  && contexts->text().contains(QStringLiteral("querying prod")),
              "M90: the kube page names the contexts and the selected one");
        hud.setKubeSnapshot(kubeSnap);
    }

    DisplaySnapshot hot = makeSnapshot("hot", "9", "95%", "10 MB", "WARN");
    hot.cpuValid = true;
    hot.cpuPercent = 95.0;
    hud.setSnapshot(hot);
    hud.setSnapshot(hot);
    hud.setSnapshot(hot);
    auto *breachIncidents =
        hud.findChild<QLabel *>(QStringLiteral("ddIncidents"));
    check(breachIncidents != nullptr
              && breachIncidents->text().contains(QStringLiteral("OPEN")),
          "a breached rule opens an incident");
    auto *dashAlerts = hud.findChild<QLabel *>(QStringLiteral("ddAlerts"));
    check(dashAlerts != nullptr
              && dashAlerts->text().contains(QStringLiteral("CPU")),
          "panel shows active alert");
    check(breachIncidents != nullptr
              && breachIncidents->text().contains(QStringLiteral("unowned")),
          "M87: an unassigned incident says unowned on the row");

    // M87: assigning an owner while the incident is open lands on the row on
    // the next tick (the fold re-reads ownership), and the fold key names the
    // correlation the defaults gave app_cpu + host_cpu.
    {
        QList<AlertRule> owned = defaultAlertRules();
        for (AlertRule &rule : owned) {
            if (rule.id == QStringLiteral("app_cpu")) {
                rule.owner = QStringLiteral("platform");
            }
        }
        hud.setMonitors(owned);
        // A monitor edit clears the rule's streak, so re-arm the breach.
        hud.setSnapshot(hot);
        hud.setSnapshot(hot);
        hud.setSnapshot(hot);
        auto *incidentRows =
            hud.findChild<QLabel *>(QStringLiteral("ddIncidents"));
        check(incidentRows != nullptr
                  && incidentRows->text().contains(
                      QStringLiteral("owner platform")),
              "M87: the incident row shows the assigned owner");
    }

    // --- M88: idle containers reach the containers table and the card -------
    {
        DockerSnapshot docker;
        docker.state = DockerState::Ok;
        DockerContainer web;
        web.id = QStringLiteral("c0ffee");
        web.name = QStringLiteral("web1");
        web.image = QStringLiteral("nginx:alpine");
        web.state = QStringLiteral("running");
        web.status = QStringLiteral("Up 3 hours");
        web.hasDepth = true;
        web.depth.cpuPercent = 0.1;
        web.depth.hasNet = true;
        web.depth.netRxBytes = 4096;
        web.depth.netTxBytes = 1024;
        docker.containers = {web};
        docker.runningCount = 1;
        hud.setDockerSnapshot(docker);

        auto *panel2 = hud.findChild<DashboardPanel *>();
        IdleLimits limits;
        IdleContainer idle;
        idle.id = QStringLiteral("c0ffee");
        idle.name = QStringLiteral("web1");
        idle.cpuPercent = 0.1;
        idle.netBytesPerSec = 12.0;
        idle.idleSeconds = 1080;
        if (panel2 != nullptr) {
            panel2->setIdleContainers({idle}, limits);
        }
        auto *dockerTable =
            hud.findChild<QTreeWidget *>(QStringLiteral("ddDockerTable"));
        check(panel2 != nullptr && dockerTable != nullptr
                  && dockerTable->columnCount() == 9,
              "M88: the containers table gained an IDLE column");
        check(dockerTable != nullptr
                  && dockerTable->topLevelItemCount() == 1
                  && dockerTable->topLevelItem(0)->text(8)
                         == QStringLiteral("18m"),
              "M88: an idle container shows how long it has been quiet");
        auto *dockerCard = hud.findChild<QLabel *>(QStringLiteral("ddDocker"));
        check(dockerCard != nullptr
                  && dockerCard->text().contains(
                      QStringLiteral("1 idle container(s)"))
                  && dockerCard->text().contains(QStringLiteral("web1 18m")),
              "M88: the containers card summarises the idle set");

        // A busy container clears the idle line again.
        if (panel2 != nullptr) {
            panel2->setIdleContainers({}, limits);
        }
        check(dockerTable != nullptr
                  && dockerTable->topLevelItem(0)->text(8).isEmpty(),
              "M88: a container that resumes work loses the idle marker");
    }

    SyntheticSnapshot synthetic;
    ProbeResult probe;
    probe.url = QStringLiteral("https://example.com");
    probe.success = true;
    probe.status = 200;
    probe.totalMs = 12.0;
    synthetic.results = {probe};
    synthetic.upCount = 1;
    hud.setSyntheticSnapshot(synthetic);
    auto *dashSynthetic = hud.findChild<QLabel *>(QStringLiteral("ddSynthetic"));
    check(dashSynthetic != nullptr
              && dashSynthetic->text().contains(QStringLiteral("example.com")),
          "panel shows synthetic check");

    DisplaySnapshot cloudSnap =
        makeSnapshot("cursor", "508637", "214.5%", "4.19 GB", "OK");
    cloudSnap.cloud.available = true;
    cloudSnap.cloud.identity.provider = CloudProvider::Aws;
    cloudSnap.cloud.identity.instanceId =
        QStringLiteral("i-0123456789abcdef0");
    cloudSnap.cloud.identity.instanceType = QStringLiteral("c7g.2xlarge");
    cloudSnap.cloud.identity.region = QStringLiteral("eu-west-1");
    cloudSnap.cloud.identity.zone = QStringLiteral("eu-west-1b");
    cloudSnap.cloud.identity.privateIp = QStringLiteral("10.0.3.17");
    cloudSnap.cloud.vcpus = 8;
    cloudSnap.cloud.uptimeSec = 41 * 86400;
    cloudSnap.cloud.ratePerHour = 0.2920;
    cloudSnap.cloud.rateKey = QStringLiteral("aws/c7g.2xlarge");
    cloudSnap.cloud.rateSource = QStringLiteral("/tmp/rates.txt");
    cloudSnap.cloud.rateImportDate = QStringLiteral("2026-01-01");
    cloudSnap.cloud.rateStaleDays = 60;
    cloudSnap.cloud.accruedUsd = 0.2920 * 41 * 24.0;
    cloudSnap.cloud.projectedMonthlyUsd = 0.2920 * 730.0;
    cloudSnap.cloud.appName = QStringLiteral("cursor");
    cloudSnap.cloud.appPid = 508637;
    cloudSnap.cloud.appCpuPercent = 214.5;
    cloudSnap.cloud.appCostPerHour =
        cloudProcessCostPerHour(0.2920, 214.5, 8);
    cloudSnap.cloud.consumers = {
        CloudConsumer{QStringLiteral("cursor"), 508637, 214.5, 0.0783},
        CloudConsumer{QStringLiteral("gopls"), 509001, 41.0, 0.0150},
    };
    // M83: the account listing is the only source of the launch time, so the
    // age tile and the fleet table cannot be faked from local uptime.
    const qint64 fleetNow = QDateTime::currentMSecsSinceEpoch();
    cloudSnap.cloud.instanceAgeSec = 3 * 86400;
    cloudSnap.cloud.launchedAtMs = fleetNow - 3 * 86400LL * 1000LL;
    cloudSnap.cloud.accruedLaunchUsd = 0.2920 * 3 * 24.0;
    CloudFleetStatus fleetStory;
    fleetStory.attempted = true;
    fleetStory.available = true;
    fleetStory.provider = CloudProvider::Aws;
    fleetStory.cliName = QStringLiteral("aws");
    fleetStory.scope = QStringLiteral("all enabled regions (3)");
    fleetStory.source =
        QStringLiteral("aws ec2 describe-regions + aws ec2 "
                       "describe-instances per region (3)");
    fleetStory.account = QStringLiteral("123456789012");
    fleetStory.homeRegion = QStringLiteral("eu-west-1");
    fleetStory.regions = {QStringLiteral("ap-south-1"),
                          QStringLiteral("eu-west-1"),
                          QStringLiteral("us-west-2")};
    fleetStory.wholeAccount = true;
    fleetStory.identitySource = QStringLiteral("aws sts get-caller-identity");
    fleetStory.fetchedAtMs = fleetNow - 120000;
    CloudFleetInstance fleetSelf;
    fleetSelf.instanceId = QStringLiteral("i-0123456789abcdef0");
    fleetSelf.name = QStringLiteral("hud-box");
    fleetSelf.instanceType = QStringLiteral("c7g.2xlarge");
    fleetSelf.state = QStringLiteral("running");
    fleetSelf.rawState = QStringLiteral("running");
    fleetSelf.region = QStringLiteral("eu-west-1");
    fleetSelf.zone = QStringLiteral("eu-west-1b");
    fleetSelf.privateIp = QStringLiteral("10.0.3.17");
    fleetSelf.launchedAtMs = fleetNow - 3 * 86400LL * 1000LL;
    fleetSelf.imageId = QStringLiteral("ami-0ubuntu");
    fleetSelf.imageName =
        QStringLiteral("Ubuntu 22.04 LTS (Jammy Jellyfish) amd64");
    fleetSelf.typeSpec = QStringLiteral("8 vCPU, 16 GiB");
    fleetSelf.architecture = QStringLiteral("arm64");
    fleetSelf.platformDetails = QStringLiteral("Linux/UNIX");
    fleetSelf.keyName = QStringLiteral("hud-key");
    fleetSelf.vpcId = QStringLiteral("vpc-0abc");
    fleetSelf.subnetId = QStringLiteral("subnet-0abc");
    fleetSelf.iamProfile =
        QStringLiteral("arn:aws:iam::123456789012:instance-profile/hud");
    fleetSelf.securityGroups = {QStringLiteral("hud-sg (sg-0abc)")};
    fleetSelf.tenancy = QStringLiteral("default");
    fleetSelf.httpTokens = QStringLiteral("required");
    fleetSelf.rootDeviceType = QStringLiteral("ebs");
    fleetSelf.rootDevice = QStringLiteral("/dev/xvda");
    fleetSelf.rootVolumeId = QStringLiteral("vol-0abc");
    fleetSelf.rootVolume = QStringLiteral("8 GiB gp3");
    fleetSelf.privateDns = QStringLiteral("ip-10-0-3-17.eu-west-1.compute.internal");
    fleetSelf.iamProfileName = QStringLiteral("hud");
    CloudFleetInstance fleetWeb;
    fleetWeb.instanceId = QStringLiteral("i-0feedface");
    fleetWeb.name = QStringLiteral("web-2");
    fleetWeb.instanceType = QStringLiteral("t4g.small");
    fleetWeb.state = QStringLiteral("running");
    fleetWeb.rawState = QStringLiteral("running");
    fleetWeb.region = QStringLiteral("us-west-2");
    fleetWeb.launchedAtMs = fleetNow - 5 * 86400LL * 1000LL;
    CloudFleetInstance fleetOld;
    fleetOld.instanceId = QStringLiteral("i-0deadbeef");
    fleetOld.name = QStringLiteral("batch-old");
    fleetOld.instanceType = QStringLiteral("t4g.small");
    fleetOld.state = QStringLiteral("stopped");
    fleetOld.rawState = QStringLiteral("stopped");
    fleetOld.region = QStringLiteral("ap-south-1");
    fleetOld.launchedAtMs = fleetNow - 12 * 86400LL * 1000LL;
    // M165: every row names the account it came from.
    for (CloudFleetInstance *row : {&fleetSelf, &fleetWeb, &fleetOld}) {
        row->accountLabel = QStringLiteral("prod");
        row->account = QStringLiteral("018326344142");
    }
    fleetStory.profileSummaries = {
        QStringLiteral("prod (018326344142) - 3 row(s)")};
    fleetStory.accounts = {QStringLiteral("018326344142")};
    fleetStory.rows = {fleetSelf, fleetWeb, fleetOld};
    fleetApplyRates(
        fleetStory,
        parseCloudRateFile(QStringLiteral("aws/c7g.2xlarge = 0.2920\n"
                                          "aws/t4g.small = 0.0208\n")),
        730.0);
    fleetResolveAges(fleetStory, fleetNow);
    fleetMarkSelf(fleetStory, cloudSnap.cloud.identity);
    // M166: one group short of its desired capacity, and a tag audit over the
    // same rows.
    CloudAsg shortGroup;
    shortGroup.name = QStringLiteral("web-prod");
    shortGroup.region = QStringLiteral("eu-west-1");
    shortGroup.desired = 3;
    shortGroup.minSize = 2;
    shortGroup.maxSize = 6;
    shortGroup.instances = 2;
    shortGroup.running = 2;
    CloudAsg scaledToZero;
    scaledToZero.name = QStringLiteral("batch-nightly");
    scaledToZero.region = QStringLiteral("us-west-2");
    scaledToZero.desired = 0;
    fleetStory.asgs = {shortGroup, scaledToZero};
    fleetStory.tagAudit = cloudTagAudit(
        fleetStory.rows, {QStringLiteral("team"), QStringLiteral("env")});
    cloudSnap.cloud.fleet = fleetStory;
    // M84: the outbound footprint card. The sampler fills this from the live
    // budget + measured sweep; here it carries a measured sweep.
    cloudSnap.cloud.footprint.enabled = true;
    cloudSnap.cloud.footprint.inventory = true;
    cloudSnap.cloud.footprint.cliName = QStringLiteral("aws");
    cloudSnap.cloud.footprint.probed = true;
    cloudSnap.cloud.footprint.identified = true;
    cloudSnap.cloud.footprint.lastSweepMs = 62;
    cloudSnap.cloud.footprint.lastRequests = 4;
    cloudSnap.cloud.footprint.ratesPath = QStringLiteral("/tmp/rates.txt");
    // M85: a CE-shaped month for the render.
    cloudSnap.cloud.spend.attempted = true;
    cloudSnap.cloud.spend.available = true;
    cloudSnap.cloud.spend.provider = CloudProvider::Aws;
    cloudSnap.cloud.spend.cliName = QStringLiteral("aws");
    cloudSnap.cloud.spend.scope = QStringLiteral("account 123456789012");
    cloudSnap.cloud.spend.source = QStringLiteral(
        "aws ce get-cost-and-usage --time-period Start=2026-10-01,"
        "End=2026-10-29");
    // M167: the split by team, with the provider's own untagged label.
    cloudSnap.cloud.spend.costGroup = QStringLiteral("team");
    cloudSnap.cloud.spend.costGroupByAccount = true;
    cloudSnap.cloud.spend.groups = {
        {QStringLiteral("payments"), QStringLiteral("123456789012"), 380.4,
         84.1},
        {QStringLiteral("No team"), QStringLiteral("123456789012"), 51.7,
         11.4},
        {QStringLiteral("data"), QStringLiteral("123456789012"), 20.0, 4.4}};
    cloudSnap.cloud.spend.periodStart = QStringLiteral("2026-10-01");
    cloudSnap.cloud.spend.periodEnd = QStringLiteral("2026-10-29");
    cloudSnap.cloud.spend.monthToDateUsd = 452.10;
    cloudSnap.cloud.spend.forecastRemainingUsd = 331.02;
    cloudSnap.cloud.spend.forecastUsd = 783.12;
    cloudSnap.cloud.spend.services = {
        CloudSpendService{
            QStringLiteral("Amazon Elastic Compute Cloud - Compute"), 380.40},
        CloudSpendService{QStringLiteral("Amazon Simple Storage Service"), 51.70},
        CloudSpendService{QStringLiteral("Amazon CloudWatch"), 20.00},
    };
    for (int day = 1; day <= 28; ++day) {
        cloudSnap.cloud.spend.days.append(
            CloudSpendDay{QStringLiteral("2026-10-%1").arg(day, 2, 10,
                                                           QLatin1Char('0')),
                          12.0 + day % 5});
    }
    // M91: the state fixture rides the same two ticks, so the drift card is
    // rendered without adding a snapshot the chart would count.
    cloudSnap.cloud.iac.available = true;
    cloudSnap.cloud.iac.path = QStringLiteral("/home/dev/tf/terraform.tfstate");
    cloudSnap.cloud.iac.stateResources = 6;
    cloudSnap.cloud.iac.cloudResources = 5;
    cloudSnap.cloud.iac.inSync = 4;
    {
        IacResource strayIac;
        strayIac.name = QStringLiteral("manually-made");
        strayIac.type = QStringLiteral("t3.micro");
        strayIac.id = QStringLiteral("i-0ccc");
        cloudSnap.cloud.iac.unmanaged = {strayIac};
        cloudSnap.cloud.iac.note = iacSummaryText(cloudSnap.cloud.iac);
    }

    // M88: the burn line rides the spend detail.
    cloudSnap.cloud.burn.valid = true;
    cloudSnap.cloud.burn.currentPerHour = 0.68;
    cloudSnap.cloud.burn.baselinePerHour = 0.64;
    cloudSnap.cloud.burn.ratio = 1.06;
    cloudSnap.cloud.burn.projectedPerHour = 0.57;
    hud.setSnapshot(cloudSnap);
    hud.setSnapshot(cloudSnap);

    auto *cloudProvider =
        hud.findChild<QLabel *>(QStringLiteral("ddCloudTileProvider"));
    auto *cloudAccrued =
        hud.findChild<QLabel *>(QStringLiteral("ddCloudTileAccrued"));
    auto *cloudMonthly =
        hud.findChild<QLabel *>(QStringLiteral("ddCloudTileMonthly"));
    auto *cloudAge =
        hud.findChild<QLabel *>(QStringLiteral("ddCloudTileAge"));
    auto *cloudTileAgeNote =
        cloudAge != nullptr
            ? cloudAge->parentWidget()->findChild<QLabel *>(
                  QStringLiteral("ddDelta"))
            : nullptr;
    auto *cloudFleet =
        hud.findChild<QTreeWidget *>(QStringLiteral("ddCloudFleet"));
    auto *cloudFleetSummary =
        hud.findChild<QLabel *>(QStringLiteral("ddCloudFleetSummary"));
    auto *cloudFleetChart =
        hud.findChild<TimeseriesChart *>(QStringLiteral("ddCloudFleetChart"));
    auto *cloudSummary =
        hud.findChild<QLabel *>(QStringLiteral("ddCloudSummary"));
    auto *cloudDetail =
        hud.findChild<QLabel *>(QStringLiteral("ddCloudDetail"));
    auto *cloudCost = hud.findChild<QLabel *>(QStringLiteral("ddCloudCost"));
    auto *cloudApp = hud.findChild<QLabel *>(QStringLiteral("ddCloudApp"));
    auto *cloudShare = hud.findChild<QLabel *>(QStringLiteral("ddCloudShare"));
    auto *cloudConsumers =
        hud.findChild<QTreeWidget *>(QStringLiteral("ddCloudConsumers"));
    auto *cloudChart =
        hud.findChild<TimeseriesChart *>(QStringLiteral("ddCloudChart"));

    check(cloudProvider != nullptr
              && cloudProvider->text() == QStringLiteral("AWS")
              && cloudAccrued != nullptr
              && cloudAccrued->text() == QStringLiteral("$287.33")
              && cloudMonthly != nullptr
              && cloudMonthly->text() == QStringLiteral("$213.16")
              && cloudAge != nullptr
              && cloudAge->text() == QStringLiteral("3d 0h"),
          "cloud page tiles show provider, instance age, accrual and "
          "projection");
    check(cloudSummary != nullptr
              && cloudSummary->text().contains(QStringLiteral("c7g.2xlarge"))
              && cloudSummary->text().contains(QStringLiteral("8 vCPU")),
          "cloud page names the instance type and vCPU count");
    check(cloudDetail != nullptr
              && cloudDetail->text().contains(QStringLiteral("eu-west-1b"))
              && cloudDetail->text().contains(QStringLiteral("10.0.3.17")),
          "cloud page renders the identity detail card");
    check(cloudCost != nullptr
              && cloudCost->text().contains(QStringLiteral("this boot"))
              && cloudCost->text().contains(
                  QStringLiteral("since launch (upper bound)"))
              && cloudCost->text().contains(QStringLiteral("60 days old")),
          "cloud cost card splits launch-age accrual from this boot and flags "
          "a stale price");
    check(cloudDetail != nullptr
              && cloudDetail->text().contains(QStringLiteral("age        3d 0h"))
              && cloudDetail->text().contains(QStringLiteral("launched "))
              && cloudDetail->text().contains(QStringLiteral("UTC")),
          "cloud detail card states the provider launch time");
    check(cloudFleet != nullptr && cloudFleet->columnCount() == 7
              && cloudFleet->topLevelItemCount() == 3
              && cloudFleet->topLevelItem(0)->text(0)
                     == QStringLiteral("* hud-box")
              && cloudFleet->topLevelItem(0)->text(1)
                     == QStringLiteral("prod")
              && cloudFleet->topLevelItem(0)->text(2)
                     == QStringLiteral("c7g.2xlarge")
              && cloudFleet->topLevelItem(0)->text(3)
                     == QStringLiteral("eu-west-1")
              && cloudFleet->topLevelItem(0)->text(4)
                     == QStringLiteral("running")
              && cloudFleet->topLevelItem(0)->text(5)
                     == QStringLiteral("3d 0h")
              && cloudFleet->topLevelItem(0)->text(6)
                     == QStringLiteral("$213.16"),
          "cloud fleet table leads with this instance, its account, region, "
          "age and monthly rate");
    {
        auto *cloudSummary =
            hud.findChild<QLabel *>(QStringLiteral("ddCloudFleetSummary"));
        check(cloudSummary != nullptr
                  && cloudSummary->text().contains(
                      QStringLiteral("profile   prod (018326344142) - 3 row(s)")),
              "cloud fleet summary names each profile and what it answered");
    }
    {
        auto *asgTable = hud.findChild<QTreeWidget *>(
            QStringLiteral("ddCloudAsg"));
        auto *asgNote =
            hud.findChild<QLabel *>(QStringLiteral("ddCloudAsgNote"));
        auto *tags = hud.findChild<QLabel *>(QStringLiteral("ddCloudTags"));
        check(asgTable != nullptr && asgTable->columnCount() == 5
                  && asgTable->topLevelItemCount() == 2
                  && asgTable->topLevelItem(0)->text(0)
                         == QStringLiteral("web-prod")
                  && asgTable->topLevelItem(0)->text(2)
                         == QStringLiteral("3")
                  && asgTable->topLevelItem(0)->text(3)
                         == QStringLiteral("2")
                  && asgTable->topLevelItem(1)->text(0)
                         == QStringLiteral("batch-nightly"),
              "cloud capacity table names the group, what it wanted, what was "
              "seen and what is running");
        // The short group's SEEN cell is the red one: a group at 2/3 is a
        // launch problem.
        const QColor shortColour =
            asgTable->topLevelItem(0)->foreground(3).color();
        check(asgNote != nullptr
                  && asgNote->text().contains(
                      QStringLiteral("1 short of desired capacity"))
                  && tags != nullptr
                  && tags->text().contains(
                      QStringLiteral("miss a required tag"))
                  && shortColour.red() > shortColour.green(),
              "cloud capacity note names the short group, the tag card names "
              "the count");
    }
    check(cloudFleet->topLevelItem(1)->text(0) == QStringLiteral("web-2")
              && cloudFleet->topLevelItem(1)->text(3)
                     == QStringLiteral("us-west-2")
              && cloudFleet->topLevelItem(1)->text(6)
                     == QStringLiteral("$15.18")
              && cloudFleet->topLevelItem(2)->text(0)
                     == QStringLiteral("batch-old")
              && cloudFleet->topLevelItem(2)->text(3)
                     == QStringLiteral("ap-south-1")
              && cloudFleet->topLevelItem(2)->text(6) == QStringLiteral("--"),
          "cloud fleet table prices running rows only and dashes a stopped one");
    check(cloudFleetSummary != nullptr
              && cloudFleetSummary->text().contains(
                  QStringLiteral("AWS fleet"))
              && cloudFleetSummary->text().contains(
                  QStringLiteral("3 instances"))
              && cloudFleetSummary->text().contains(
                  QStringLiteral("2 running"))
              && cloudFleetSummary->text().contains(
                  QStringLiteral("$228.34/month"))
              && cloudFleetSummary->text().contains(
                  QStringLiteral("all enabled regions (3)"))
              && cloudFleetSummary->text().contains(
                  QStringLiteral("account   123456789012 (aws sts "
                                 "get-caller-identity)"))
              && cloudFleetSummary->text().contains(
                  QStringLiteral("self      hud-box")),
          "cloud fleet summary counts the listing, names the account and the "
          "region scope, and states the self row");
    auto *cloudPreflight =
        hud.findChild<QLabel *>(QStringLiteral("ddCloudPreflight"));
    auto *cloudRefresh =
        hud.findChild<QPushButton *>(QStringLiteral("ddCloudRefresh"));
    check(cloudPreflight != nullptr
              && cloudPreflight->text().contains(
                  QStringLiteral("ec2 describe-regions"))
              && cloudPreflight->text().contains(
                  QStringLiteral("ec2 describe-instances"))
              && cloudPreflight->text().contains(
                  QStringLiteral("no Cost Explorer"))
              && cloudRefresh != nullptr
              && cloudRefresh->text() == QStringLiteral("CHECK NOW"),
          "cloud page states exactly what CHECK NOW runs and what it will not");
    {
        auto *rail = hud.findChild<QListWidget *>(QStringLiteral("ddRail"));
        auto state = std::make_shared<std::pair<bool, bool>>(false, false);
        const auto refreshConn = QObject::connect(
            &hud, &HudWindow::cloudRefreshRequested,
            [state]() { state->first = true; });
        const auto visibleConn = QObject::connect(
            &hud, &HudWindow::cloudPageVisibleChanged,
            [state](bool visible) { state->second = visible; });
        if (cloudRefresh != nullptr) {
            cloudRefresh->click();
        }
        if (rail != nullptr) {
            rail->setCurrentRow(0);
            for (int i = 0; i < rail->count(); ++i) {
                if (rail->item(i)->text() == QStringLiteral("Cloud")) {
                    rail->setCurrentRow(i);
                    break;
                }
            }
        }
        QObject::disconnect(refreshConn);
        QObject::disconnect(visibleConn);
        check(state->first && state->second,
              "cloud page: CHECK NOW and page visibility reach the sampler");
    }
    check(cloudFleetChart != nullptr && cloudFleetChart->sampleCount() == 2,
          "cloud fleet chart follows the running count per tick");
    // A count has no half ticks: the running-instances axis steps by whole
    // numbers even when the series is flat at 1 (screenshot: 0, 0.2, 0.4).
    check(chartAxisStep(1e-9, true) == 1.0 && chartAxisStep(1.0, true) == 1.0
              && chartAxisStep(4.0, true) == 1.0
              && chartAxisStep(100.0, true) == 20.0
              && chartAxisStep(1.0, false) < 1.0,
          "charts: a count axis steps by whole numbers only");
    auto *cloudFleetDetail =
        hud.findChild<QLabel *>(QStringLiteral("ddCloudFleetDetail"));
    auto *cloudFleetDetailB =
        hud.findChild<QLabel *>(QStringLiteral("ddCloudFleetDetailB"));
    // The detail is two columns; assert over the pair.
    const QString fleetDetailText =
        cloudFleetDetail != nullptr && cloudFleetDetailB != nullptr
            ? cloudFleetDetail->text() + QLatin1Char('\n')
                  + cloudFleetDetailB->text()
            : QString();
    check(cloudFleetDetail != nullptr
              && fleetDetailText.contains(QStringLiteral("Ubuntu 22.04 LTS"))
              && fleetDetailText.contains(QStringLiteral("8 vCPU, 16 GiB"))
              && fleetDetailText.contains(QStringLiteral("hud-key"))
              && fleetDetailText.contains(QStringLiteral("required"))
              && fleetDetailText.contains(QStringLiteral("8 GiB gp3 ebs"))
              && fleetDetailText.contains(QStringLiteral("ip-10-0-3-17")),
          "cloud fleet detail names the OS, the type spec and the settings");
    {
        // Selecting another row must describe that row, not the self row.
        cloudFleet->setCurrentItem(cloudFleet->topLevelItem(1));
        check((cloudFleetDetail->text() + cloudFleetDetailB->text()).contains(
                  QStringLiteral("i-0feedface")),
              "cloud fleet detail follows the selected row");
        cloudFleet->setCurrentItem(cloudFleet->topLevelItem(0));
    }
    auto *cloudFleetNote =
        hud.findChild<QLabel *>(QStringLiteral("ddCloudFleetNote"));
    check(cloudFleetNote != nullptr
              && cloudFleetNote->text().contains(
                  QStringLiteral("* this instance"))
              && cloudFleetNote->text().contains(
                  QStringLiteral("running rows only")),
          "cloud fleet note explains the star, the age source and the sum");
    auto *cloudFootprint =
        hud.findChild<QLabel *>(QStringLiteral("ddCloudFootprint"));
    check(cloudFootprint != nullptr
              && cloudFootprint->text().contains(
                  QStringLiteral("169.254.169.254"))
              && cloudFootprint->text().contains(
                  QStringLiteral("every 5 min"))
              && cloudFootprint->text().contains(
                  QStringLiteral("last 62 ms / 4 request(s)"))
              && cloudFootprint->text().contains(
                  QStringLiteral("aws every 10 min"))
              && cloudFootprint->text().contains(
                  QStringLiteral("no credential is read or stored"))
              && cloudFootprint->text().contains(QStringLiteral("/tmp/rates.txt")),
          "cloud footprint card states every outbound action, cadence and "
          "guarantee");
    {
        // Design pass: the three cards that used to reserve blank space now
        // hug their rows, and the reference card folds.
        auto *cloudScrollPage =
            hud.findChild<QTreeWidget *>(QStringLiteral("ddCloudFleet"));
        const int rowHeight = cloudScrollPage != nullptr
                                  ? cloudScrollPage->sizeHintForRow(0)
                                  : 0;
        check(cloudScrollPage != nullptr && rowHeight > 0
                  && cloudScrollPage->height()
                         <= cloudScrollPage->header()->sizeHint().height()
                                + 5 * rowHeight + 16,
              "cloud instances card is its rows, not a stretched box");
        auto *asgTable =
            hud.findChild<QTreeWidget *>(QStringLiteral("ddCloudAsg"));
        check(asgTable != nullptr && asgTable->height()
                                         <= asgTable->header()->sizeHint().height()
                                                + 2 * asgTable->sizeHintForRow(0)
                                                + 16,
              "cloud capacity card hugs its two groups");
        // The Cloud page has more than one disclosure now (IaC and the cost
        // model are folded too), so the toggle is the one in the card that
        // holds the footprint label - not simply the first in the page.
        auto *footprint =
            hud.findChild<QLabel *>(QStringLiteral("ddCloudFootprint"));
        QToolButton *toggle = nullptr;
        for (QToolButton *candidate :
             hud.findChildren<QToolButton *>(QStringLiteral("ddDisclosure"))) {
            QWidget *card = candidate->parentWidget();
            if (card != nullptr && footprint != nullptr
                && card->findChild<QLabel *>(QStringLiteral("ddCloudFootprint"))
                       == footprint) {
                toggle = candidate;
                break;
            }
        }
        check(toggle != nullptr && footprint != nullptr
                  && footprint->isHidden(),
              "the footprint card starts folded");
        if (toggle != nullptr && footprint != nullptr) {
            toggle->click();
            check(!footprint->isHidden(),
                  "the disclosure opens the footprint card");
            toggle->click();
            check(footprint->isHidden(),
                  "the disclosure folds it again");
        }

        // The Cloud page reads as three screens - account, spend, hygiene -
        // not one 2,500 px column. The instances table lives on the account
        // page, the spend summary on the spend page, the footprint on hygiene.
        auto *cloudStack = hud.findChild<QStackedWidget *>(
            QStringLiteral("ddCloudPages"));
        const auto cloudTabs =
            hud.findChildren<QPushButton *>(QStringLiteral("ddCloudTab"));
        auto *instances = hud.findChild<QTreeWidget *>(
            QStringLiteral("ddCloudFleet"));
        auto *spendSummary = hud.findChild<QLabel *>(
            QStringLiteral("ddCloudSpendSummary"));
        check(cloudStack != nullptr && cloudTabs.size() == 3,
              "cloud: the page carries account, spend and hygiene tabs");
        if (cloudStack != nullptr && cloudTabs.size() == 3) {
            check(cloudStack->currentIndex() == 0
                      && instances != nullptr
                      && cloudStack->widget(0)->isAncestorOf(instances),
                  "cloud: the account tab holds the instances table");
            cloudTabs.at(1)->click();
            check(cloudStack->currentIndex() == 1
                      && spendSummary != nullptr
                      && cloudStack->widget(1)->isAncestorOf(spendSummary),
                  "cloud: the spend tab holds the billed spend");
            cloudTabs.at(2)->click();
            check(cloudStack->currentIndex() == 2 && footprint != nullptr
                      && cloudStack->widget(2)->isAncestorOf(footprint),
                  "cloud: the hygiene tab holds the footprint");
            cloudTabs.at(0)->click();
        }
    }

    // M85: billed spend. The fixture carries a real CE-shaped fold: $452.10
    // billed, +$331.02 forecast for the rest of the month.
    auto *cloudSpendSummary =
        hud.findChild<QLabel *>(QStringLiteral("ddCloudSpendSummary"));
    auto *cloudSpendDetail =
        hud.findChild<QLabel *>(QStringLiteral("ddCloudSpendDetail"));
    auto *cloudSpendServices =
        hud.findChild<QTreeWidget *>(QStringLiteral("ddCloudSpendServices"));
    auto *cloudSpendChart =
        hud.findChild<TimeseriesChart *>(QStringLiteral("ddCloudSpendChart"));
    check(cloudSpendDetail != nullptr
              && cloudSpendDetail->text().contains(
                  QStringLiteral("now $0.6800/h"))
              && cloudSpendDetail->text().contains(
                  QStringLiteral("baseline $0.6400/h")),
          "M88: the spend card states the burn rate and the baseline");
    check(cloudSpendSummary != nullptr
              && cloudSpendSummary->text().contains(
                  QStringLiteral("month to date $452.10"))
              && cloudSpendSummary->text().contains(
                  QStringLiteral("month end $783.12"))
              && cloudSpendSummary->text().contains(
                  QStringLiteral("(+$331.02 forecast)")),
          "cloud spend card states billed, month end and the forecast");
    check(cloudSpendDetail != nullptr
              && cloudSpendDetail->text().contains(
                  QStringLiteral("2026-10-01 .. 2026-10-29"))
              && cloudSpendDetail->text().contains(
                  QStringLiteral("unblended cost")),
          "cloud spend detail names the window and the metric");
    check(cloudSpendServices != nullptr && cloudSpendServices->topLevelItemCount() >= 2
              && cloudSpendServices->topLevelItem(0)->text(0)
                     == QStringLiteral("Amazon Elastic Compute Cloud - Compute")
              && cloudSpendServices->topLevelItem(0)->text(1)
                     .contains(QStringLiteral("$")),
          "cloud spend table lists services with their share");
    check(cloudSpendChart != nullptr && cloudSpendChart->sampleCount() > 1,
          "cloud spend chart carries the daily series");
    {
        auto *teams =
            hud.findChild<QTreeWidget *>(QStringLiteral("ddCloudTeams"));
        auto *teamsNote =
            hud.findChild<QLabel *>(QStringLiteral("ddCloudTeamsNote"));
        check(teams != nullptr && teams->topLevelItemCount() == 3
                  && teams->topLevelItem(0)->text(0)
                         == QStringLiteral("payments")
                  && teams->topLevelItem(0)->text(1)
                         .contains(QStringLiteral("84.1%"))
                  && teams->topLevelItem(0)->text(2)
                         == QStringLiteral("123456789012")
                  && teams->topLevelItem(1)->text(0)
                         == QStringLiteral("No team"),
              "cloud spend by tag lists each team, its share and its account, "
              "including the provider's untagged label");
        check(teamsNote != nullptr
                  && teamsNote->text().contains(QStringLiteral("untagged usage")),
              "cloud spend by tag states where untagged usage lands");
    }
    check(cloudApp != nullptr
              && cloudApp->text().contains(QStringLiteral("cursor"))
              && cloudApp->text().contains(QStringLiteral("214.5%")),
          "cloud app card shows the focused process share");
    check(cloudConsumers != nullptr
              && cloudConsumers->topLevelItemCount() == 2
              && cloudConsumers->topLevelItem(0)->text(0)
                     == QStringLiteral("cursor")
              && cloudConsumers->topLevelItem(0)->text(1)
                     == QStringLiteral("508637")
              && cloudConsumers->topLevelItem(0)->text(3)
                     == QStringLiteral("$0.0783"),
          "cloud consumer table lists the focused app processes");
    check(cloudShare != nullptr
              && cloudShare->text().contains(QStringLiteral("vCPU")),
          "cloud share note states the formula");
    auto *cloudIac = hud.findChild<QLabel *>(QStringLiteral("ddCloudIac"));
    check(cloudIac != nullptr
              && cloudIac->text().contains(QStringLiteral("6 state resource(s)"))
              && cloudIac->text().contains(QStringLiteral("1 unmanaged")),
          "M91: the cloud page states the terraform drift");
    check(cloudChart != nullptr && cloudChart->sampleCount() == 2,
          "cloud chart charts one app-cost sample per tick");

    DisplaySnapshot cloudGated = makeSnapshot("idle", "7", "0%", "10 MB", "OK");
    hud.setSnapshot(cloudGated);
    check(cloudProvider != nullptr
              && cloudProvider->text() == QStringLiteral("--")
              && cloudAccrued != nullptr
              && cloudAccrued->text() == QStringLiteral("--")
              && cloudMonthly != nullptr
              && cloudMonthly->text() == QStringLiteral("--")
              && cloudAge != nullptr
              && cloudAge->text() == QStringLiteral("--"),
          "cloud page falls back to dashes off a cloud instance");
    check(cloudIac != nullptr
              && cloudIac->text().contains(QStringLiteral("terraform_state")),
          "M91: with no state configured the card names the config key");
    check(cloudFleetSummary != nullptr
              && cloudFleetSummary->text().contains(
                  QStringLiteral("no cloud instance identified"))
              && cloudFleet != nullptr
              && cloudFleet->topLevelItemCount() == 1
              && cloudFleet->topLevelItem(0)->text(0)
                     == cloudFleetSummary->text()
              && cloudFleetChart != nullptr
              && cloudFleetChart->sampleCount() == 2,
          "cloud fleet card states the gate off a cloud instance and charts "
          "nothing");
    check(cloudSummary != nullptr
              && cloudSummary->text().contains(
                  QStringLiteral("no instance metadata service")),
          "cloud page states the gate instead of showing a blank card");
    check(cloudConsumers != nullptr
              && cloudConsumers->topLevelItemCount() == 1
              && cloudConsumers->topLevelItem(0)->text(0)
                     == QStringLiteral("cloud: unavailable"),
          "cloud consumer table states the gate, never an empty list");
    {
        // The AGE tile follows a running instance; with nothing running it
        // falls back to the most recently launched row and names its state, so
        // a stopped box never reads like a live one.
        DisplaySnapshot cliScope = cloudSnap;
        cliScope.cloud.identity.instanceId.clear();
        cliScope.cloud.instanceAgeSec = -1;
        cliScope.cloud.accruedUsd = -1.0;
        cliScope.cloud.projectedMonthlyUsd = -1.0;
        hud.setSnapshot(cliScope);
        check(cloudAge->text() == QStringLiteral("3d 0h")
                  && cloudTileAgeNote != nullptr
                  && cloudTileAgeNote->text()
                         == QStringLiteral("hud-box · running"),
              "cloud tiles follow a running instance when the account has one");
        for (CloudFleetInstance &row : cliScope.cloud.fleet.rows) {
            row.state = QStringLiteral("stopped");
        }
        hud.setSnapshot(cliScope);
        // "Last that ran" is the most recent launch, not the oldest row.
        check(cloudAge->text() == QStringLiteral("3d 0h")
                  && cloudTileAgeNote->text()
                         == QStringLiteral("hud-box · stopped"),
              "cloud tiles fall back to the last instance that ran, with its "
              "state");
    }

    if (moreButton2 && panel) {
        moreButton2->click();
        check(hud.isExpanded() && !panel->isHidden(),
              "MORE expands the overlay in place");
        check(moreButton2->text() == QStringLiteral("COLLAPSE"),
              "CONSOLE -> COLLAPSE");

        auto *rail = hud.findChild<QListWidget *>(QStringLiteral("ddRail"));
        if (rail != nullptr) {
            constexpr int kRailCount = 35;
            bool allPagesReachable = rail->count() == kRailCount;
            const int settingsRow = kRailCount - 1;
            allPagesReachable = allPagesReachable
                && rail->item(kRailCount - 5)->text() == QStringLiteral("Cost")
                && rail->item(kRailCount - 4)->text() == QStringLiteral("Cloud")
                && rail->item(kRailCount - 3)->text() == QStringLiteral("Fleet")
                && rail->item(kRailCount - 2)->text() == QStringLiteral("Team")
                && rail->item(settingsRow)->text() == QStringLiteral("Settings");
            rail->setCurrentRow(settingsRow);
            const auto *stack =
                hud.findChild<QStackedWidget *>(QStringLiteral("ddViews"));
            allPagesReachable = allPagesReachable && stack != nullptr
                && stack->currentIndex() == settingsRow;
            auto *software =
                hud.findChild<QLabel *>(QStringLiteral("ddSettingsInfo"));
            allPagesReachable = allPagesReachable && software != nullptr
                && software->text().contains(QStringLiteral("version"));
            rail->setCurrentRow(kRailCount - 3);
            allPagesReachable = allPagesReachable && stack != nullptr
                && stack->currentIndex() == kRailCount - 3
                && hud.findChild<QLabel *>(
                       QStringLiteral("ddCloudTileProvider"))
                       != nullptr;
            rail->setCurrentRow(kRailCount - 2);
            allPagesReachable = allPagesReachable && stack != nullptr
                && stack->currentIndex() == kRailCount - 2
                && hud.findChild<QLabel *>(
                       QStringLiteral("ddTeamTileMachines"))
                       != nullptr;
            // Integrations: the coverage board sits after Instrumentation, and
            // its OPEN buttons navigate to the page that owns a source.
            int integRow = -1;
            int instrRow = -1;
            int tracesRow = -1;
            for (int i = 0; i < rail->count(); ++i) {
                const QString text = rail->item(i)->text();
                if (text == QStringLiteral("Integrations")) {
                    integRow = i;
                } else if (text == QStringLiteral("Instrumentation")) {
                    instrRow = i;
                } else if (text == QStringLiteral("Traces")) {
                    tracesRow = i;
                }
            }
            check(integRow > instrRow && tracesRow == integRow + 1,
                  "integrations: the rail places the board after "
                  "Instrumentation");
            rail->setCurrentRow(integRow);
            QApplication::processEvents();
            const auto states = hud.findChildren<QLabel *>(
                QStringLiteral("ddIntegrationState"));
            auto *summary = hud.findChild<QLabel *>(
                QStringLiteral("ddIntegrationSummary"));
            auto *checklist = hud.findChild<QLabel *>(
                QStringLiteral("ddIntegrationChecklist"));
            check(states.size() == 20,
                  "integrations: every compiled-in source has a state cell");
            check(summary != nullptr
                      && summary->text().contains(QStringLiteral("live")),
                  "integrations: the summary counts the board");
            check(checklist != nullptr
                      && checklist->text().contains(QStringLiteral("/6")),
                  "integrations: the first-run checklist renders");
            const auto opens = hud.findChildren<QPushButton *>(
                QStringLiteral("ddIntegrationOpen"));
            check(!opens.isEmpty(),
                  "integrations: a tile with a detail page offers OPEN");
            if (!opens.isEmpty()) {
                opens.first()->click();
                QApplication::processEvents();
                check(rail->currentItem() != nullptr
                          && rail->currentItem()->text()
                                 == QStringLiteral("Host"),
                      "integrations: OPEN jumps to the owning page");
            }

            rail->setCurrentRow(0);
            check(allPagesReachable,
                  "rail switches pages and Settings view carries info, with "
                  "Team between Fleet and Settings");
        } else {
            check(false, "rail exists");
        }

        {
            // M94: the Fleet page reads a peer summary. A peer that stopped
            // answering must not print a percentage of its last memory guess,
            // and this machine always sits first with no config to write.
            const qint64 fleetNow = QDateTime::currentMSecsSinceEpoch();
            FleetStatus fleet;
            fleet.enabled = true;
            fleet.share = true;
            fleet.tokenConfigured = true;
            fleet.selfName = QStringLiteral("here");
            fleet.pollMs = 5000;
            fleet.timeoutMs = 2000;
            fleet.lastPollMs = fleetNow;
            FleetPeer hot;
            hot.name = QStringLiteral("hot-box");
            hot.address = QStringLiteral("127.0.0.1:9107");
            hot.url = QStringLiteral("http://127.0.0.1:9107/api/v1/snapshot");
            hot.configured = true;
            hot.online = true;
            hot.everSeen = true;
            hot.lastAttemptMs = fleetNow;
            hot.lastSeenMs = fleetNow;
            hot.latencyMs = 12;
            hot.cpuPercent = 88.0;
            hot.memTotalKb = 4000000;
            hot.memAvailableKb = 1000000;
            hot.load1 = 12.5;
            hot.uptimeSec = 86400;
            hot.version = QStringLiteral("0.11.2");
            hot.labels = {{QStringLiteral("env"), QStringLiteral("prod")},
                          {QStringLiteral("team"), QStringLiteral("data")}};
            FleetPeer dead;
            dead.name = QStringLiteral("dead-box");
            dead.address = QStringLiteral("127.0.0.1:9108");
            dead.url = QStringLiteral("http://127.0.0.1:9108/api/v1/snapshot");
            dead.configured = true;
            dead.error = QStringLiteral("Connection refused");
            dead.lastAttemptMs = fleetNow;
            // Values from the last poll that DID answer: a down peer must not
            // render them as if they were current.
            dead.memTotalKb = 4000000;
            dead.memAvailableKb = 2000000;
            fleet.peers = {hot, dead};
            hud.setFleetSnapshot(fleet);

            auto *fleetTable =
                hud.findChild<QTreeWidget *>(QStringLiteral("ddFleetTable"));
            auto *fleetPeers =
                hud.findChild<QLabel *>(QStringLiteral("ddFleetTilePeers"));
            auto *fleetDown =
                hud.findChild<QLabel *>(QStringLiteral("ddFleetTileDown"));
            check(fleetPeers != nullptr
                      && fleetPeers->text() == QStringLiteral("1 / 2")
                      && fleetDown != nullptr
                      && fleetDown->text() == QStringLiteral("1"),
                  "fleet tiles count the peers, never this machine");
            check(fleetTable != nullptr && fleetTable->topLevelItemCount() == 3
                      && fleetTable->topLevelItem(0)->text(0).startsWith(
                          QStringLiteral("* "))
                      && fleetTable->topLevelItem(1)->text(0)
                             == QStringLiteral("hot-box")
                      && fleetTable->topLevelItem(1)->text(2)
                             == QStringLiteral("25%")
                      && fleetTable->topLevelItem(2)->text(0)
                             == QStringLiteral("dead-box"),
                  "fleet table leads with this machine and lists each peer");
            check(fleetTable->topLevelItem(1)->text(6)
                          == QStringLiteral("env=prod team=data")
                      && fleetTable->topLevelItem(1)->toolTip(6)
                             == QStringLiteral("env=prod team=data"),
                  "a fleet row shows its labels and keeps the full set on "
                  "hover");
            check(fleetTable->topLevelItem(2)->text(1) == QStringLiteral("--")
                      && fleetTable->topLevelItem(2)->text(2)
                             == QStringLiteral("--")
                      && fleetTable->topLevelItem(2)->text(3)
                             == QStringLiteral("--")
                      && fleetTable->topLevelItem(2)->text(5).contains(
                          QStringLiteral("down")),
                  "a peer that stopped answering shows dashes, not a stale "
                  "reading");
            auto *fleetSummary =
                hud.findChild<QLabel *>(QStringLiteral("ddFleetSummary"));
            check(fleetSummary != nullptr
                      && fleetSummary->text().contains(
                          QStringLiteral("2 peer")),
                  "fleet summary states what is polled");

            // An agentless peer rides the same table: host readings only, and
            // the row says so instead of showing zeros for what it cannot see.
            FleetPeer agentless;
            agentless.name = QStringLiteral("build-02");
            agentless.address = QStringLiteral("ssh://ops@build-02");
            agentless.configured = true;
            agentless.agentless = true;
            agentless.online = true;
            agentless.everSeen = true;
            agentless.lastSeenMs = fleetNow - 2000;
            agentless.hostname = QStringLiteral("build-02");
            agentless.version = QStringLiteral("agentless (ssh, Linux 6.8.0)");
            agentless.memTotalKb = 8000000;
            agentless.memAvailableKb = 2000000;
            agentless.load1 = 0.75;
            agentless.uptimeSec = 3600;
            FleetPeer pending;
            pending.name = QStringLiteral("edge");
            pending.address = QStringLiteral("ssh://ops@edge");
            pending.configured = true;
            pending.agentless = true;
            pending.connecting = true;
            hud.setFleetSshPeers({agentless, pending});
            check(fleetTable->topLevelItemCount() == 5
                      && fleetTable->topLevelItem(3)->text(0)
                             == QStringLiteral("build-02")
                      && fleetTable->topLevelItem(3)->text(1)
                             == QStringLiteral("--")
                      && fleetTable->topLevelItem(3)->text(2)
                             == QStringLiteral("25%")
                      && fleetTable->topLevelItem(3)->text(5)
                             .startsWith(QStringLiteral("online"))
                      && fleetTable->topLevelItem(4)->text(5)
                             == QStringLiteral("connecting"),
                  "an agentless peer joins the table with its own state");
            fleetTable->setCurrentItem(fleetTable->topLevelItem(3));
            auto *fleetDetail =
                hud.findChild<QLabel *>(QStringLiteral("ddFleetDetail"));
            check(fleetDetail != nullptr
                      && fleetDetail->text().contains(
                          QStringLiteral("agentless (ssh)"))
                      && fleetDetail->text().contains(
                          QStringLiteral("host only")),
                  "the agentless detail names the mechanism and its limit");
            hud.setFleetSshPeers({});

            // M159: labels on the table, and a filter that scopes the rows,
            // the tiles and the detail. This machine never disappears.
            {
                FleetStatus labelled = fleet;
                hot.labels = fleetParseLabels(
                    QStringLiteral("role=db env=prod team=data"));
                dead.labels = fleetParseLabels(
                    QStringLiteral("role=web env=dev team=web"));
                labelled.peers = {hot, dead};
                labelled.selfLabels =
                    fleetParseLabels(QStringLiteral("role=workstation env=dev"));
                hud.setFleetSnapshot(labelled);
                check(fleetTable->topLevelItemCount() == 3
                          && fleetTable->topLevelItem(0)->text(6)
                                 == QStringLiteral("role=workstation env=dev")
                          && fleetTable->topLevelItem(1)->text(6)
                                 == QStringLiteral("role=db env=prod "
                                                   "team=data"),
                      "fleet table carries the authored labels");
                auto *filter = hud.findChild<QComboBox *>(
                    QStringLiteral("ddFleetFilter"));
                check(filter != nullptr && filter->count() == 7
                          && filter->itemText(0)
                                 == QStringLiteral("all peers (2)")
                          && filter->itemText(1)
                                 == QStringLiteral("env=dev (1)"),
                      "the fleet filter lists every key=value with its count");
                const int prod = filter->findData(QStringLiteral("env=prod"));
                filter->setCurrentIndex(prod);
                check(fleetTable->topLevelItemCount() == 2
                          && fleetTable->topLevelItem(0)->text(0).startsWith(
                              QStringLiteral("* "))
                          && fleetTable->topLevelItem(1)->text(0)
                                 == QStringLiteral("hot-box")
                          && fleetPeers->text() == QStringLiteral("1 / 1")
                          && fleetSummary->text().startsWith(
                              QStringLiteral("filter env=prod - ")),
                      "a label filter scopes rows, tiles and summary");
                fleetTable->setCurrentItem(fleetTable->topLevelItem(1));
                check(fleetDetail->text().contains(
                          QStringLiteral("role=db env=prod team=data")),
                      "the filtered row's detail carries its labels");
                filter->setCurrentIndex(filter->findData(
                    QStringLiteral("team=web")));
                check(fleetTable->topLevelItemCount() == 2
                          && fleetTable->topLevelItem(1)->text(0)
                                 == QStringLiteral("dead-box")
                          && fleetTable->topLevelItem(1)->text(6)
                                 == QStringLiteral("role=web env=dev "
                                                   "team=web"),
                      "the filter follows a different label");
                filter->setCurrentIndex(0);
                check(fleetTable->topLevelItemCount() == 3,
                      "all peers restores every row");
                labelled.peers = {hot};
                hud.setFleetSnapshot(labelled);
                const int gone = filter->findData(QStringLiteral("team=web"));
                check(gone < 0
                          && filter->currentData().toString().isEmpty()
                          && fleetTable->topLevelItemCount() == 2,
                      "a filter whose label disappears resets to all peers");

                // M163: grouping adds one header row per value and keeps this
                // machine at the top; the counts are the fleet's own.
                auto *group = hud.findChild<QComboBox *>(
                    QStringLiteral("ddFleetGroup"));
                check(group != nullptr && group->count() == 4
                          && group->itemText(0) == QStringLiteral("none")
                          && group->findData(QStringLiteral("env")) >= 0,
                      "the fleet group picker lists the label keys");
                // The filter block above left one peer on screen; grouping is
                // tested against a fleet of two labels.
                FleetStatus grouped = fleet;
                grouped.peers = {hot, dead};
                hud.setFleetSnapshot(grouped);
                group->setCurrentIndex(
                    group->findData(QStringLiteral("env")));
                const auto *note =
                    hud.findChild<QLabel *>(QStringLiteral("ddFleetNote"));
                // self + 2 group headers + 2 peers: prod (hot) and dev (dead).
                check(fleetTable->topLevelItemCount() == 5
                          && fleetTable->topLevelItem(0)->text(0).startsWith(
                              QStringLiteral("* "))
                          && fleetTable->topLevelItem(1)->text(0)
                                 == QStringLiteral("env = dev - 1 peer(s), "
                                                   "0 online, 1 down")
                          && fleetTable->topLevelItem(2)->text(0)
                                 == QStringLiteral("dead-box")
                          && fleetTable->topLevelItem(3)->text(0)
                                 == QStringLiteral("env = prod - 1 peer(s), "
                                                   "1 online, worst cpu 88%")
                          && fleetTable->topLevelItem(4)->text(0)
                                 == QStringLiteral("hot-box"),
                      "grouping inserts a header per value, members under it");
                check(note != nullptr
                          && note->text().contains(
                              QStringLiteral("grouped by env - 2 group(s)")),
                      "the note states the grouping and its group count");
                group->setCurrentIndex(0);
                check(fleetTable->topLevelItemCount() == 3,
                      "grouping off restores the plain table");
            }
        }

        {
            // M151: the relay's fleet on the Team page. Self sits first and is
            // not counted; a silent machine shows dashes and its age, never a
            // last reading presented as current.
            const qint64 teamNow = QDateTime::currentMSecsSinceEpoch();
            TeamStatus team;
            team.enabled = true;
            team.configured = true;
            team.tokenConfigured = true;
            team.url = QStringLiteral("https://relay.example.test");
            team.selfId = QStringLiteral("m-self");
            team.actor = QStringLiteral("kay");
            team.answered = true;
            team.asOfMs = teamNow;
            team.fetchedAtMs = teamNow - 1000;
            TeamMachine here;
            here.id = QStringLiteral("m-self");
            here.name = QStringLiteral("workstation");
            here.state = QStringLiteral("reporting");
            here.lastSeenMs = teamNow - 1000;
            here.intervalMs = 15000;
            here.latest.present = true;
            here.latest.tsMs = teamNow - 1000;
            here.latest.cpu = 12.5;
            here.latest.memAvailableKb = 4194304;
            here.latest.load1 = 0.42;
            TeamMachine quiet;
            quiet.id = QStringLiteral("m-quiet");
            quiet.name = QStringLiteral("gate-02");
            quiet.state = QStringLiteral("silent");
            quiet.lastSeenMs = teamNow - 240000;
            quiet.intervalMs = 15000;
            quiet.latest.present = true;
            quiet.latest.tsMs = teamNow - 240000;
            quiet.latest.cpu = 99.0;
            quiet.latest.memAvailableKb = 1024;
            quiet.latest.load1 = 9.99;
            team.machines = {here, quiet};
            TeamCheck apiCheck;
            apiCheck.id = QStringLiteral("c-api");
            apiCheck.name = QStringLiteral("api prod");
            apiCheck.kind = QStringLiteral("http");
            apiCheck.target = QStringLiteral("https://api.example.com/");
            apiCheck.state = QStringLiteral("up");
            apiCheck.enabled = true;
            apiCheck.intervalS = 60;
            apiCheck.lastCheckedAtMs = teamNow - 30000;
            apiCheck.lastLatencyMs = 12;
            apiCheck.certExpiresAtMs = teamNow + 10LL * 86400000;
            TeamCheck dbCheck;
            dbCheck.id = QStringLiteral("c-db");
            dbCheck.name = QStringLiteral("db");
            dbCheck.kind = QStringLiteral("tcp");
            dbCheck.target = QStringLiteral("10.0.0.4:5432");
            dbCheck.state = QStringLiteral("down");
            dbCheck.enabled = true;
            dbCheck.intervalS = 30;
            dbCheck.lastCheckedAtMs = teamNow - 20000;
            dbCheck.lastError = QStringLiteral("connection refused");
            team.checks = {apiCheck, dbCheck};
            team.checksAnswered = true;
            team.checksAsOfMs = teamNow;
            team.statusPage.configured = true;
            team.statusPage.answered = true;
            team.statusPage.name = QStringLiteral("Acme");
            team.statusPage.state = QStringLiteral("degraded");
            TeamStatusComponent statusComp;
            statusComp.name = QStringLiteral("api prod");
            statusComp.unit = QStringLiteral("probes");
            statusComp.state = QStringLiteral("outage");
            statusComp.up = 0;
            statusComp.total = 4;
            statusComp.coverage = 25.0;
            statusComp.coverageText = QStringLiteral("25%");
            team.statusPage.components = {statusComp};
            TeamStatusIncident statusInc;
            statusInc.title = QStringLiteral("api prod is down");
            statusInc.severity = QStringLiteral("critical");
            statusInc.component = QStringLiteral("api prod");
            statusInc.state = QStringLiteral("open");
            team.statusPage.active = {statusInc};
            hud.setTeamStatus(team);

            auto *statusPage =
                hud.findChild<QLabel *>(QStringLiteral("ddTeamStatusPage"));
            check(statusPage != nullptr
                      && statusPage->text().contains(QStringLiteral("Acme"))
                      && statusPage->text().contains(QStringLiteral("25%"))
                      && statusPage->text().contains(
                          QStringLiteral("api prod is down")),
                  "team: the status page preview names components and "
                  "incidents");

            auto *teamTable =
                hud.findChild<QTreeWidget *>(QStringLiteral("ddTeamTable"));
            auto *teamMachines =
                hud.findChild<QLabel *>(QStringLiteral("ddTeamTileMachines"));
            auto *teamSilent =
                hud.findChild<QLabel *>(QStringLiteral("ddTeamTileSilent"));
            check(teamTable != nullptr && teamTable->topLevelItemCount() == 2
                      && teamTable->topLevelItem(0)->text(0)
                             == QStringLiteral("* workstation")
                      && teamTable->topLevelItem(1)->text(0)
                             == QStringLiteral("gate-02"),
                  "team table leads with this machine, marked and named");
            check(teamMachines != nullptr
                      && teamMachines->text() == QStringLiteral("1")
                      && teamSilent != nullptr
                      && teamSilent->text() == QStringLiteral("1"),
                  "team tiles count the relay's fleet without this machine");
            check(teamTable->topLevelItem(1)->text(2)
                          .contains(QStringLiteral("silent"))
                      && teamTable->topLevelItem(1)->text(3)
                             == QStringLiteral("--")
                      && teamTable->topLevelItem(1)->text(4)
                             == QStringLiteral("--")
                      && teamTable->topLevelItem(1)->text(5)
                             == QStringLiteral("--"),
                  "a silent machine shows dashes in every value column");
            auto *teamSummary =
                hud.findChild<QLabel *>(QStringLiteral("ddTeamSummary"));
            check(teamSummary != nullptr
                      && teamSummary->text().contains(
                          QStringLiteral("1 machine(s)")),
                  "team summary states the fleet the relay reported");

            auto *checksTable = hud.findChild<QTreeWidget *>(
                QStringLiteral("ddTeamChecksTable"));
            auto *checksSummary = hud.findChild<QLabel *>(
                QStringLiteral("ddTeamChecksSummary"));
            auto *checksDetail = hud.findChild<QLabel *>(
                QStringLiteral("ddTeamChecksDetail"));
            check(checksTable != nullptr
                      && checksTable->topLevelItemCount() == 2
                      && checksTable->topLevelItem(0)->text(0)
                             == QStringLiteral("api prod")
                      && checksTable->topLevelItem(0)->text(1)
                             == QStringLiteral("http")
                      && checksTable->topLevelItem(0)->text(2)
                             == QStringLiteral("up")
                      && checksTable->topLevelItem(0)->text(3)
                             == QStringLiteral("https://api.example.com/")
                      && checksTable->topLevelItem(0)->text(4)
                             == QStringLiteral("30s ago")
                      && checksTable->topLevelItem(0)->text(5)
                             == QStringLiteral("12 ms")
                      && checksTable->topLevelItem(0)->text(6)
                             == QStringLiteral("10d"),
                  "team checks table carries every relay field");
            check(checksTable->topLevelItem(1)->text(2)
                          == QStringLiteral("down")
                      && checksTable->topLevelItem(1)->text(6)
                             == QStringLiteral("--"),
                  "a down check without a certificate says so");
            check(checksSummary != nullptr
                      && checksSummary->text().contains(
                          QStringLiteral("2 check(s)"))
                      && checksSummary->text().contains(
                          QStringLiteral("1 down")),
                  "team checks summary counts the board");
            checksTable->setCurrentItem(checksTable->topLevelItem(1));
            check(checksDetail != nullptr
                      && checksDetail->text().contains(
                          QStringLiteral("error connection refused")),
                  "selecting a check shows its last error");

            // M161: labels on the relay's fleet, and a filter that narrows the
            // table without pretending the tiles are scoped too.
            here.labels = {{QStringLiteral("env"), QStringLiteral("prod")},
                           {QStringLiteral("owner"), QStringLiteral("ana")},
                           {QStringLiteral("role"), QStringLiteral("workstation")}};
            quiet.labels = {{QStringLiteral("env"), QStringLiteral("dev")},
                            {QStringLiteral("role"), QStringLiteral("gateway")}};
            TeamMachine bare;
            bare.id = QStringLiteral("m-bare");
            bare.name = QStringLiteral("edge-03");
            bare.state = QStringLiteral("reporting");
            bare.lastSeenMs = teamNow;
            bare.intervalMs = 15000;
            team.machines = {here, quiet, bare};
            hud.setTeamStatus(team);

            check(teamTable->topLevelItemCount() == 3
                      && teamTable->topLevelItem(0)->text(1)
                             == QStringLiteral("env=prod owner=ana "
                                               "role=workstation")
                      && teamTable->topLevelItem(1)->text(1)
                             == QStringLiteral("env=dev role=gateway")
                      && teamTable->topLevelItem(2)->text(1)
                             == QStringLiteral("no labels"),
                  "an unlabelled relay machine reads 'no labels', not blank");
            check(teamTable->topLevelItem(0)->toolTip(1).contains(
                      QStringLiteral("owner ana"))
                      && teamTable->topLevelItem(1)->toolTip(1)
                             == QStringLiteral("env=dev role=gateway"),
                  "the team label cell keeps the whole set and the owner on "
                  "hover");
            auto *teamLabels =
                hud.findChild<QLabel *>(QStringLiteral("ddTeamLabels"));
            check(teamLabels != nullptr
                      && teamLabels->text().contains(
                          QStringLiteral("2 of 3 machine(s) labelled"))
                      && teamLabels->text().contains(
                          QStringLiteral("2 env(s)")),
                  "the team label line counts labels, teams and envs");

            auto *teamFilter =
                hud.findChild<QComboBox *>(QStringLiteral("ddTeamFilter"));
            // 3 labelled pairs on this machine + 2 on the quiet one + all.
            check(teamFilter != nullptr && teamFilter->count() == 6
                      && teamFilter->itemText(0)
                             == QStringLiteral("all machines (3)"),
                  "the team filter lists every label with its count");
            teamFilter->setCurrentIndex(
                teamFilter->findData(QStringLiteral("env=dev")));
            check(teamTable->topLevelItemCount() == 2
                      && teamTable->topLevelItem(0)->text(0).startsWith(
                          QStringLiteral("* "))
                      && teamTable->topLevelItem(1)->text(0)
                             == QStringLiteral("gate-02")
                      && teamTable->topLevelItem(1)->text(1)
                             == QStringLiteral("env=dev role=gateway"),
                  "the team filter narrows the table and keeps this machine");
            auto *teamNote =
                hud.findChild<QLabel *>(QStringLiteral("ddTeamNote"));
            check(teamNote != nullptr
                      && teamNote->text().contains(
                          QStringLiteral("tiles above are workspace totals")),
                  "the filter says the tiles are not scoped");
            teamFilter->setCurrentIndex(0);
            check(teamTable->topLevelItemCount() == 3,
                  "all machines restores every relay row");

            // Not linked: the page names both switches instead of an empty
            // table, and a 404 has its own sentence.
            TeamStatus unlinked;
            hud.setTeamStatus(unlinked);
            check(teamSummary != nullptr
                      && teamSummary->text().contains(
                          QStringLiteral("[remote] enabled"))
                      && teamSummary->text().contains(QStringLiteral("token")),
                  "team page names [remote] enabled and token when unlinked");
            TeamStatus missing;
            missing.enabled = true;
            missing.tokenConfigured = false;
            missing.configured = false;
            missing.url = QStringLiteral("https://relay.example.test");
            hud.setTeamStatus(missing);
            check(teamSummary->text().contains(QStringLiteral("[remote] token=")),
                  "team page names the missing token");
            TeamStatus refusal;
            refusal.enabled = true;
            refusal.configured = true;
            refusal.tokenConfigured = true;
            refusal.url = QStringLiteral("https://relay.example.test");
            refusal.httpStatus = 404;
            hud.setTeamStatus(refusal);
            check(teamSummary->text()
                      == QStringLiteral(
                          "relay does not recognise this token (404)"),
                  "team page states a 404 in the exact relay words");
        }

        {
            // M152: the incident queue and the three verbs. Two presses for a
            // close, one for an ack, and the switch is the reason a button is
            // dead - never a quiet no-op.
            const qint64 now = QDateTime::currentMSecsSinceEpoch();
            TeamStatus team;
            team.enabled = true;
            team.configured = true;
            team.actions = true;
            team.tokenConfigured = true;
            team.url = QStringLiteral("https://relay.example.test");
            team.selfId = QStringLiteral("m-self");
            team.actor = QStringLiteral("kay");
            team.answered = true;
            team.asOfMs = now;
            team.fetchedAtMs = now - 1000;
            TeamIncident open;
            open.id = QStringLiteral("11111111-1111-4111-8111-111111111111");
            open.ruleId = QStringLiteral("app_cpu");
            open.machineId = QStringLiteral("m-self");
            open.severity = QStringLiteral("critical");
            open.title = QStringLiteral("focused app CPU high");
            open.state = QStringLiteral("open");
            open.openedAtMs = now - 120000;
            TeamIncident acked = open;
            acked.id = QStringLiteral("22222222-2222-4222-8222-222222222222");
            acked.title = QStringLiteral("disk almost full");
            acked.severity = QStringLiteral("warning");
            acked.state = QStringLiteral("acknowledged");
            acked.acknowledgedBy = QStringLiteral("ana");
            acked.owner = QStringLiteral("ana");
            team.incidents = {open, acked};
            team.incidentsAnswered = true;
            hud.setTeamStatus(team);

            auto *incidentTable = hud.findChild<QTreeWidget *>(
                QStringLiteral("ddTeamIncidentTable"));
            auto *ackButton =
                hud.findChild<QPushButton *>(QStringLiteral("ddTeamAck"));
            auto *closeButton =
                hud.findChild<QPushButton *>(QStringLiteral("ddTeamClose"));
            auto *actionStatus = hud.findChild<QLabel *>(
                QStringLiteral("ddTeamActionStatus"));
            check(incidentTable != nullptr
                      && incidentTable->topLevelItemCount() == 2
                      && incidentTable->topLevelItem(1)->text(3)
                             == QStringLiteral("ack by ana"),
                  "team incidents: the relay's holder is shown, not assumed");
            int ackCount = 0;
            QString ackedId;
            QObject::connect(&hud, &HudWindow::teamAckRequested,
                             [&ackCount, &ackedId](const TeamIncident &incident) {
                                 ++ackCount;
                                 ackedId = incident.id;
                             });
            int closeCount = 0;
            QObject::connect(&hud, &HudWindow::teamCloseRequested,
                             [&closeCount](const TeamIncident &) { ++closeCount; });

            incidentTable->setCurrentItem(incidentTable->topLevelItem(0));
            check(ackButton != nullptr && ackButton->isEnabled(),
                  "team actions: ack is live when the switch, token and "
                  "selection allow it");
            ackButton->click();
            check(ackCount == 1 && ackedId == open.id,
                  "team actions: ack posts once for the selected incident");
            check(incidentTable->topLevelItem(0)->text(3)
                      == QStringLiteral("ack by you (pending)"),
                  "team actions: the ack row is optimistic until the read");
            ackButton->click();
            check(ackCount == 1, "team actions: a pending ack is not sent twice");

            // The server says somebody else has it: the next read wins.
            acked.acknowledgedBy = QStringLiteral("ana");
            TeamStatus ackedByOther = team;
            ackedByOther.incidents = {acked};
            hud.setTeamStatus(ackedByOther);
            check(incidentTable->topLevelItem(0)->text(3)
                      == QStringLiteral("ack by ana"),
                  "team actions: server truth replaces the optimistic row");

            hud.setTeamStatus(team);
            incidentTable->setCurrentItem(incidentTable->topLevelItem(0));
            closeButton->click();
            check(closeCount == 0
                      && closeButton->text().startsWith(
                          QStringLiteral("PRESS AGAIN:")),
                  "team actions: close names its target before it acts");
            closeButton->click();
            check(closeCount == 1,
                  "team actions: the second press closes exactly once");
            check(incidentTable->topLevelItem(0)->text(3)
                      == QStringLiteral("closed by you (pending)"),
                  "team actions: the close row is optimistic until the read");

            // A refusal reverts the row and keeps the relay's words.
            hud.setTeamActionStatus(TeamAction::Ack, open.id, false, 403,
                                    QStringLiteral("token is read-only"));
            check(actionStatus != nullptr
                      && actionStatus->text().startsWith(
                          QStringLiteral("not applied:"))
                      && actionStatus->text().contains(
                          QStringLiteral("token is read-only"))
                      && !ackButton->isEnabled(),
                  "team actions: a read-only refusal disables the verbs with the "
                  "exact reason");

            // The switch is named when actions are off, and a press does
            // nothing at all.
            TeamStatus switchedOff = team;
            switchedOff.actions = false;
            switchedOff.actionsBlocked.clear();
            hud.setTeamStatus(switchedOff);
            const int before = ackCount;
            incidentTable->setCurrentItem(incidentTable->topLevelItem(0));
            ackButton->click();
            check(!ackButton->isEnabled() && ackCount == before
                      && actionStatus->text().contains(
                          QStringLiteral("[remote] actions=true")),
                  "team actions: the off switch is named and no verb is sent");
        }

        {
            // M169: grouping on the Team page, and the label silence with its
            // two-press arm. The matcher is the label pair the relay accepts.
            const qint64 now = QDateTime::currentMSecsSinceEpoch();
            TeamStatus labelled;
            labelled.enabled = true;
            labelled.configured = true;
            labelled.actions = true;
            labelled.tokenConfigured = true;
            labelled.url = QStringLiteral("https://relay.example.test");
            labelled.selfId = QStringLiteral("m-self");
            labelled.actor = QStringLiteral("hud-box");
            labelled.answered = true;
            labelled.asOfMs = now;
            labelled.fetchedAtMs = now - 1000;
            TeamMachine first;
            first.id = QStringLiteral("m-self");
            first.name = QStringLiteral("workstation");
            first.state = QStringLiteral("reporting");
            first.lastSeenMs = now - 2000;
            first.intervalMs = 15000;
            first.labels = {{QStringLiteral("env"), QStringLiteral("prod")},
                            {QStringLiteral("role"), QStringLiteral("builder")}};
            TeamMachine second;
            second.id = QStringLiteral("m-2");
            second.name = QStringLiteral("gate-02");
            second.state = QStringLiteral("silent");
            second.lastSeenMs = now - 900000;
            second.intervalMs = 15000;
            second.labels = {{QStringLiteral("env"), QStringLiteral("dev")}};
            TeamMachine third;
            third.id = QStringLiteral("m-3");
            third.name = QStringLiteral("edge-03");
            third.state = QStringLiteral("reporting");
            third.lastSeenMs = now - 2000;
            third.intervalMs = 15000;
            labelled.machines = {first, second, third};
            labelled.counts.total = 3;
            labelled.counts.reporting = 2;
            labelled.counts.silent = 1;
            hud.setTeamStatus(labelled);

            auto *groupCombo =
                hud.findChild<QComboBox *>(QStringLiteral("ddTeamGroup"));
            check(groupCombo != nullptr && groupCombo->count() == 3
                      && groupCombo->itemText(0)
                             == QStringLiteral("(none)")
                      && groupCombo->findData(QStringLiteral("env")) >= 0,
                  "team group: the picker offers (none) and the label keys");

            auto *silenceMatcher = hud.findChild<QComboBox *>(
                QStringLiteral("ddTeamSilenceLabelMatcher"));
            auto *silenceButton = hud.findChild<QPushButton *>(
                QStringLiteral("ddTeamSilenceLabel"));
            check(silenceMatcher != nullptr && silenceMatcher->count() == 3
                      && silenceMatcher->findData(QStringLiteral("env=prod"))
                             >= 0
                      && silenceButton != nullptr && silenceButton->isEnabled(),
                  "team label silence: the page offers the fleet's label pairs");

            groupCombo->setCurrentIndex(
                groupCombo->findData(QStringLiteral("env")));
            auto *teamTable =
                hud.findChild<QTreeWidget *>(QStringLiteral("ddTeamTable"));
            QString header;
            for (int i = 0; i < teamTable->topLevelItemCount(); ++i) {
                if (!teamTable->topLevelItem(i)->data(0, Qt::UserRole)
                         .toString()
                         .size()) {
                    header = teamTable->topLevelItem(i)->text(0);
                    break;
                }
            }
            check(header.startsWith(QStringLiteral("env = dev - 1 machine(s)"))
                      || header.startsWith(
                          QStringLiteral("env = prod - 2 machine(s)")),
                  "team group: a header names the group and its counts");

            int silenced = 0;
            QString seenMatcher;
            const auto conn = QObject::connect(
                panel, &DashboardPanel::teamLabelSilenceRequested,
                [&silenced, &seenMatcher, &check](
                    const QString &matcher, int minutes) {
                    ++silenced;
                    seenMatcher = matcher;
                    check(minutes == 30,
                          "team label silence: the window is 30 minutes");
                });
            silenceMatcher->setCurrentIndex(
                silenceMatcher->findData(QStringLiteral("env=prod")));
            silenceButton->click();
            check(silenced == 0
                      && silenceButton->text().contains(
                          QStringLiteral("PRESS AGAIN")),
                  "team label silence: the first press only arms it");
            silenceButton->click();
            check(silenced == 1 && seenMatcher == QStringLiteral("env=prod"),
                  "team label silence: the second press posts the pair");
            QObject::disconnect(conn);
            groupCombo->setCurrentIndex(0);
        }

        SettingsInfo info;
        info.version = QStringLiteral("9.9.9-test");
        info.configPath = QStringLiteral("/tmp/crowsnest.conf");
        info.configError = QStringLiteral("bad key");
        info.logPath = QStringLiteral("/tmp/hud.log");
        info.autostartLine = QStringLiteral("on");
        hud.setSettingsInfo(info);
        auto *softwareInfo =
            hud.findChild<QLabel *>(QStringLiteral("ddSettingsInfo"));
        check(softwareInfo != nullptr
                  && softwareInfo->text().contains(QStringLiteral("9.9.9-test"))
                  && softwareInfo->text().contains(QStringLiteral("bad key")),
              "settings info applied to the SOFTWARE card");

        {
            // Settings -> Remote: SEND TEST reaches the window (one synthetic
            // alert through the configured receiver).
            auto *test = hud.findChild<QPushButton *>(
                QStringLiteral("ddWebhookTest"));
            auto seen = std::make_shared<bool>(false);
            const auto conn = QObject::connect(
                panel, &DashboardPanel::webhookTestRequested,
                [seen]() { *seen = true; });
            if (test != nullptr) {
                test->click();
            }
            QObject::disconnect(conn);
            check(test != nullptr
                      && test->text() == QStringLiteral("SEND TEST") && *seen,
                  "settings remote card can send a webhook test");
        }

        const QList<Alert> richAlerts = {Alert{
            QStringLiteral("id-1"), QStringLiteral("host cpu"),
            QStringLiteral("95%"), QStringLiteral("high"), 95.0, 0}};
        panel->setAlerts(richAlerts);
        auto *alertsText = hud.findChild<QLabel *>(QStringLiteral("ddAlerts"));
        check(alertsText != nullptr
                  && alertsText->text().contains(QStringLiteral("#d1685f")),
              "alert severity marker colorized");

        {
            // The SLO burn monitor reads the tracked SLO, not a made-up
            // number: a hot window fires it on the Alerts page.
            DisplaySnapshot sloSnap = withProcs;
            sloSnap.slo.available = true;
            sloSnap.slo.total = 500;
            sloSnap.slo.good = 480;
            sloSnap.slo.bad = 20;
            sloSnap.slo.budgetRemaining = 0.32;
            SloWindow hotWindow;
            hotWindow.label = QStringLiteral("1h");
            hotWindow.hours = 1.0;
            hotWindow.burnRate = 9.5;
            SloWindow calmWindow;
            calmWindow.label = QStringLiteral("3d");
            calmWindow.hours = 72.0;
            calmWindow.burnRate = 1.1;
            sloSnap.slo.windows = {hotWindow, calmWindow};
            hud.setSnapshot(sloSnap);
            hud.setSnapshot(sloSnap);
            auto *sloAlerts =
                hud.findChild<QLabel *>(QStringLiteral("ddAlerts"));
            check(sloAlerts != nullptr
                      && sloAlerts->text().contains(
                          QStringLiteral("burning too fast"))
                      && sloAlerts->text().contains(
                          QStringLiteral("9.5x burn on the 1h window")),
                  "the slo burn monitor fires from the tracked slo");
            DisplaySnapshot recovered = sloSnap;
            hotWindow.burnRate = 0.5;
            recovered.slo.windows = {hotWindow, calmWindow};
            for (int i = 0; i < 8; ++i) {
                hud.setSnapshot(recovered);
            }
            check(!sloAlerts->text().contains(
                      QStringLiteral("burning too fast")),
                  "a recovered slo clears the burn alert");
        }

        {
            // A monitor's runbook is a link on the alert row.
            Alert linked = richAlerts.first();
            linked.runbook = QStringLiteral("https://runbooks.test/host-cpu");
            panel->setAlerts({linked});
            check(alertsText->text().contains(
                      QStringLiteral("href=\"https://runbooks.test/host-cpu\""))
                      && alertsText->text().contains(QStringLiteral("runbook")),
                  "alert row carries the runbook link");
            panel->setAlerts(richAlerts);
        }


        QString generalText;
        QList<QPushButton *> exportButtons;
        for (QLabel *label :
             hud.findChildren<QLabel *>(QStringLiteral("ddSettingsInfo"))) {
            if (label->text().contains(QStringLiteral("export&nbsp;"))) {
                generalText = label->text();
            }
        }
        for (QPushButton *button : hud.findChildren<QPushButton *>()) {
            if (button->text().startsWith(QStringLiteral("EXPORT"))) {
                exportButtons.append(button);
            }
        }
        check(generalText.contains(QStringLiteral("export&nbsp;")),
              "settings GENERAL card carries the export row");

        {
            // M76: the GENERAL card states the live metrics endpoint, its
            // bind and whether a token guards it.
            SettingsInfo metricsInfo = info;
            metricsInfo.metricsLine =
                QStringLiteral("http://0.0.0.0:9107/metrics "
                               "(bearer token required)");
            hud.setSettingsInfo(metricsInfo);
            QString metricsText;
            for (QLabel *label :
                 hud.findChildren<QLabel *>(QStringLiteral("ddSettingsInfo"))) {
                if (label->text().contains(QStringLiteral("prometheus&nbsp;"))) {
                    metricsText = label->text();
                }
            }
            check(metricsText.contains(
                      QStringLiteral("http://0.0.0.0:9107/metrics"))
                      && metricsText.contains(
                          QStringLiteral("bearer token required")),
                  "settings GENERAL card states the metrics auth state");
            hud.setSettingsInfo(info);
        }
        {
            // M82: the GENERAL card states the metadata probe + price age.
            SettingsInfo cloudInfo = info;
            cloudInfo.cloudLine =
                QStringLiteral("imds 169.254.169.254 - read only, "
                               "3 price(s) at /tmp/rates.txt (60 days old)");
            hud.setSettingsInfo(cloudInfo);
            QString cloudText;
            for (QLabel *label :
                 hud.findChildren<QLabel *>(QStringLiteral("ddSettingsInfo"))) {
                if (label->text().contains(QStringLiteral("cloud&nbsp;"))) {
                    cloudText = label->text();
                }
            }
            check(cloudText.contains(QStringLiteral("169.254.169.254"))
                      && cloudText.contains(QStringLiteral("60 days old")),
                  "settings GENERAL card states the cloud probe and price age");
            hud.setSettingsInfo(info);
        }
        {
            // M84: the console measures itself. A tick with a measured cost
            // and footprint must reach the GENERAL card as three rows.
            DisplaySnapshot selfSnap;
            selfSnap.self.available = true;
            selfSnap.self.cpuPercent = 6.04;
            selfSnap.self.rssKb = 36864.0;
            QList<TickSection> sections;
            sections.append(TickSection{QStringLiteral("processes"), 41.2});
            sections.append(TickSection{QStringLiteral("host"), 3.1});
            selfSnap.tick = tickbudget::summarize(
                sections, 62.0, QList<double>{40.0, 62.0, 84.0});
            hud.setSnapshot(selfSnap);
            QString costText;
            for (QLabel *label :
                 hud.findChildren<QLabel *>(QStringLiteral("ddSettingsInfo"))) {
                if (label->text().contains(QStringLiteral("self&nbsp;cost&nbsp;"))) {
                    costText = label->text();
                }
            }
            check(costText.contains(QStringLiteral("cpu 6.04%"))
                      && costText.contains(QStringLiteral("rss 36.0 MB")),
                  "settings GENERAL card states Crowsnest's own cpu and rss");
            check(costText.contains(QStringLiteral("tick&nbsp;"))
                      && costText.contains(QStringLiteral("62 ms"))
                      && costText.contains(QStringLiteral("worst 84 ms")),
                  "settings GENERAL card states the tick cost and its window");
            check(costText.contains(QStringLiteral("sections&nbsp;"))
                      && costText.contains(QStringLiteral("processes"))
                      && costText.contains(QStringLiteral("host")),
                  "settings GENERAL card names the slowest sections");
        }
        check(exportButtons.size() == 2,
              "settings DIAGNOSTICS card carries both export buttons");

        auto exportPathFrom = [](const QString &text) {
            const int arrow = text.lastIndexOf(QStringLiteral("-> "));
            if (arrow < 0) {
                return QString();
            }
            const int stop = text.indexOf(QLatin1Char('<'), arrow);
            return text.mid(arrow + 3,
                            stop < 0 ? -1 : stop - arrow - 3).trimmed();
        };

        for (QPushButton *button : exportButtons) {
            const QString format =
                button->text().endsWith(QStringLiteral("JSON"))
                    ? QStringLiteral("json")
                    : QStringLiteral("csv");
            button->click();
            QString updated;
            for (QLabel *label : hud.findChildren<QLabel *>(
                     QStringLiteral("ddSettingsInfo"))) {
                if (label->text().contains(QStringLiteral("export&nbsp;"))) {
                    updated = label->text();
                }
            }
            const QString path = exportPathFrom(updated);
            QFile history(path);
            const bool opened =
                !path.isEmpty() && path.endsWith(QLatin1Char('.') + format)
                && history.open(QIODevice::ReadOnly);
            const QByteArray body = opened ? history.readAll() : QByteArray();
            if (opened) {
                history.close();
            }
            if (format == QStringLiteral("csv")) {
                const QString text = QString::fromUtf8(body);
                check(opened && text.startsWith(
                                    QStringLiteral("# hostname;interval;"
                                                   "timestamp;APP;app_pid;")),
                      "HUD export writes the CSV header");
                check(text.count(QLatin1Char('\n')) >= 2,
                      "HUD export writes one row per sampled tick");
            } else {
                const QJsonObject root =
                    QJsonDocument::fromJson(body).object();
                const QJsonObject envelope =
                    root.value(QStringLiteral("crowsnest")).toObject();
                check(opened
                          && envelope.value(QStringLiteral("samples"))
                                 .toArray()
                                 .size()
                          >= 1,
                      "HUD export writes the JSON envelope");
            }
            check(QFile::remove(path), "HUD export leaves a real file behind");
        }

        // M81 Settings page: KPI tiles, the collection-scope matrix and
        // the COPY REPORT flare analog.
        // The accent picker's window contract. Both halves are a reported bug:
        // a parentless dialog is the only one that lands in front of the
        // always-on-top tool window, and the same parentless dialog was the
        // window whose close quit the process (a tool window does not count for
        // quitOnLastWindowClosed). Pick a colour -> OK -> the HUD disappeared
        // and the colour was never applied.
        {
            QColorDialog dialog(QColor(QStringLiteral("#4a86c4")));
            DashboardPanel::configureAccentDialog(dialog);
            check(!dialog.testAttribute(Qt::WA_QuitOnClose),
                  "accent picker: closing it cannot quit the HUD");
            check((dialog.windowFlags() & Qt::WindowStaysOnTopHint) != 0,
                  "accent picker: it opens above the always-on-top HUD");
            check(dialog.testOption(QColorDialog::DontUseNativeDialog)
                      && !dialog.testOption(QColorDialog::ShowAlphaChannel),
                  "accent picker: it keeps the app palette and hides alpha");
        }

        // The picker driven end to end: the button opens the dialog, the
        // dialog's OK must reach the theme, and the process must still be here
        // afterwards (the reported bug: OK closed the HUD and the colour was
        // never applied). A modal exec() spins a nested loop, so the dialog is
        // driven from a timer; the 3 s watchdog closes it if it never appeared,
        // so a broken picker fails the check instead of hanging the suite.
        {
            auto *pick = static_cast<QPushButton *>(nullptr);
            for (QPushButton *button : hud.findChildren<QPushButton *>()) {
                if (button->text() == QStringLiteral("PICK")) {
                    pick = button;
                }
            }
            check(pick != nullptr, "accent picker: the PICK button exists");
            if (pick != nullptr) {
                QString picked;
                const QMetaObject::Connection pickedConnection =
                    QObject::connect(panel, &DashboardPanel::appearanceChanged,
                                     [&picked](const QString &accent, int,
                                               const QString &) {
                                         picked = accent;
                                     });
                QTimer::singleShot(120, [&]() {
                    if (auto *dialog = qobject_cast<QColorDialog *>(
                            QApplication::activeModalWidget())) {
                        dialog->setCurrentColor(
                            QColor(QStringLiteral("#e0b050")));
                        dialog->accept();
                    }
                });
                QTimer::singleShot(3000, []() {
                    if (auto *dialog = QApplication::activeModalWidget()) {
                        dialog->close();
                    }
                });
                pick->click();
                // The receiver captured a stack string; leaving it connected
                // would let a later preset click write into dead storage (the
                // M86 ASan lesson).
                QObject::disconnect(pickedConnection);
                check(picked == QStringLiteral("#e0b050"),
                      "accent picker: OK applies the chosen colour");
                check(QCoreApplication::instance() != nullptr,
                      "accent picker: the process is still running after OK");
                // Put the default back: the rest of this block asserts against
                // the shipped palette.
                for (QAbstractButton *button : panel->findChildren<QAbstractButton *>()) {
                    if (button->text() == QStringLiteral("Classic")) {
                        button->click();
                    }
                }
            }
        }

        // Settings architecture: one section at a time behind a sub-nav, not a
        // single scroll of every card the app owns.
        {
            auto *nav = hud.findChild<QListWidget *>(
                QStringLiteral("ddSettingsNav"));
            auto *pages = hud.findChild<QStackedWidget *>(
                QStringLiteral("ddSettingsPages"));
            check(nav != nullptr && pages != nullptr
                      && nav->count() == 5 && pages->count() == nav->count(),
                  "settings: five sections behind a sub-nav");
            if (nav != nullptr && pages != nullptr) {
                nav->setCurrentRow(0);
                const int first = pages->currentIndex();
                nav->setCurrentRow(3);
                check(first == 0 && pages->currentIndex() == 3,
                      "settings: the sub-nav selects one section at a time");
                nav->setCurrentRow(0);
            }
        }

        auto *scopeLabel =
            hud.findChild<QLabel *>(QStringLiteral("ddSettingsScope"));
        check(scopeLabel != nullptr
                  && scopeLabel->text().contains(
                      QStringLiteral("collection surfaces live on")),
              "settings: COLLECTION SCOPE counts the live surfaces");
        // The line states the count and then the caveat: which surfaces this OS
        // gates, or that none are. On Linux every surface is live, so asserting
        // a specific gated name here would be asserting the runner's OS.
        const QString scopeText = scopeLabel->text();
        check(scopeText.contains(QStringLiteral("gated here: "))
                  || scopeText.contains(
                      QStringLiteral("nothing is gated on this OS")),
              "settings: the scope line always states the gated outcome");
        check(!scopeText.contains(QStringLiteral("<table"))
                  && scopeText.count(QStringLiteral("<br/>")) <= 1,
              "settings: the scope is two lines, not a wall of cells");

        auto *tileVersion = hud.findChild<QLabel *>(
            QStringLiteral("ddSettingsTileVersion"));
        auto *tileRefresh = hud.findChild<QLabel *>(
            QStringLiteral("ddSettingsTileRefresh"));
        auto *tileMonitors = hud.findChild<QLabel *>(
            QStringLiteral("ddSettingsTileMonitors"));
        auto *tileSilenced = hud.findChild<QLabel *>(
            QStringLiteral("ddSettingsTileSilenced"));
        check(tileVersion != nullptr
                  && tileVersion->text() == QStringLiteral("9.9.9-test"),
              "settings: the version tile states the build");
        check(tileRefresh != nullptr
                  && tileRefresh->text() == QStringLiteral("1s"),
              "settings: the refresh tile states the cadence");
        check(tileMonitors != nullptr && tileMonitors->text().toInt() >= 10,
              "settings: the monitor tile counts the rules");
        check(tileSilenced != nullptr
                  && tileSilenced->text() == QStringLiteral("0"),
              "settings: the silence tile starts at zero");

        SilenceRule liveSilence;
        liveSilence.matcher = QStringLiteral("app_cpu");
        liveSilence.startsAtMs = QDateTime::currentMSecsSinceEpoch() - 1000;
        liveSilence.endsAtMs = QDateTime::currentMSecsSinceEpoch() + 60000;
        liveSilence.comment = QStringLiteral("deploy");
        panel->setSilences({liveSilence});
        check(tileSilenced->text() == QStringLiteral("1")
                  && tileSilenced->styleSheet().contains(
                      QStringLiteral("#c9a24a")),
              "settings: a live silence turns the tile amber");
        panel->setSilences({});

        {
            // M98: the paid-tier reporter's row carries the spool, not only the
            // verdict - a buffered report is a fact the user must be able to
            // read, and a dropped one more so. Driven through the same builder
            // the runner uses, so the row cannot drift from the card.
            RemoteOptions remoteOptions;
            remoteOptions.enabled = true;
            remoteOptions.url = QStringLiteral("relay.example.test");
            remoteOptions.token = QStringLiteral("0123456789abcdef0123456789abcd");
            remoteOptions.intervalMs = 15000;
            remoteOptions.spoolMb = 8;
            RemoteReportState remoteState;
            remoteState.lastClass = RemoteClass::Ok;
            remoteState.lastStatus = 200;
            remoteState.lastLatencyMs = 12;
            remoteState.sent = 3;
            remoteState.lastOkMs = 1762000000000LL;
            remoteState.spoolOn = true;
            remoteState.spooled = 2;
            remoteState.spoolCapacity = 509;
            remoteState.spoolDropped = 1;
            hud.setRemoteInfo(remoteInfoFor(remoteOptions, remoteState,
                                            remoteState.lastOkMs));
            // The delivery card is a two-column table (its values wrap), so
            // the row is found by the spool text it is the only carrier of.
            QString remoteText;
            for (QLabel *label : hud.findChildren<QLabel *>(
                     QStringLiteral("ddSettingsInfo"))) {
                if (label->text().contains(QStringLiteral("spooled"))) {
                    remoteText = label->text();
                }
            }
            check(remoteText.contains(QStringLiteral("3 sent"))
                      && remoteText.contains(QStringLiteral("2 spooled"))
                      && remoteText.contains(QStringLiteral("1 dropped")),
                  "settings GENERAL card states what the remote spool holds and "
                  "what it lost");
        }

        {
            // M99: the disclosure card, one assertion per line - a card that
            // renders is not a card that tells the truth (the M85 lesson).
            auto cardText = [&hud]() {
                auto *label =
                    hud.findChild<QLabel *>(QStringLiteral("ddRemoteReport"));
                return label == nullptr ? QString() : label->text();
            };
            check(!cardText().isEmpty(),
                  "remote card: the disclosure card exists");

            RemoteOptions cardOff;
            hud.setRemoteInfo(remoteInfoFor(cardOff, RemoteReportState{}, 0));
            const QString offText = cardText();
            check(offText.contains(
                      QStringLiteral("off - nothing leaves this machine")),
                  "remote card: a disabled config reads off");
            check(!offText.contains(QStringLiteral("https://")),
                  "remote card: a disabled config names no relay address");
            check(!offText.contains(QStringLiteral("token       set")),
                  "remote card: a disabled config shows no token value");

            RemoteOptions cardOn;
            cardOn.enabled = true;
            cardOn.url = QStringLiteral("relay.example.test");
            cardOn.token = QStringLiteral("0123456789abcdef0123456789abcd");
            cardOn.intervalMs = 15000;
            cardOn.spoolMb = 8;
            RemoteReportState cardState;
            cardState.lastClass = RemoteClass::Ok;
            cardState.lastStatus = 200;
            cardState.lastLatencyMs = 210;
            cardState.sent = 5;
            cardState.lastOkMs = 1762000000000LL;
            cardState.spoolOn = true;
            cardState.spooled = 2;
            cardState.spoolCapacity = 509;
            cardState.spoolDropped = 1;
            RemoteIdentity cardIdentity;
            cardIdentity.id = QStringLiteral("9f2c1b7a-6a4e-4f21-9a0d-2b7c5e1f8a34");
            cardIdentity.name = QStringLiteral("build-box");
            cardIdentity.note = QStringLiteral(
                "9f2c1b7a-6a4e-4f21-9a0d-2b7c5e1f8a34 (name build-box)");
            hud.setRemoteInfo(remoteInfoFor(cardOn, cardState,
                                            cardState.lastOkMs, cardIdentity));
            const QString onText = cardText();
            check(onText.contains(QStringLiteral(
                      "on -> https://relay.example.test/api/v1/ingest")),
                  "remote card: an enabled config names the exact ingest URL");
            check(onText.contains(QStringLiteral("set (30 chars")),
                  "remote card: the token row states the length, not the value");
            check(onText.contains(QStringLiteral("2 queued of 509, 1 dropped")),
                  "remote card: the spool row states the queue and the losses");
            check(onText.contains(QStringLiteral("delivered 210 ms")),
                  "remote card: the last row states a delivery");
            check(onText.contains(QStringLiteral("+ host cpu")),
                  "remote card: the scope matrix lists what is sent");
            check(onText.contains(QStringLiteral("- process list")),
                  "remote card: the scope matrix states what is not sent");
            // Rows are key/value cells now, so each claim is asserted on the
            // text a reader sees, not on the spaces that used to align it.
            check(onText.contains(QStringLiteral(">never sent<"))
                      && onText.contains(
                          QStringLiteral("process list, command lines")),
                  "remote card: the closing promise is the literal never-sent "
                  "list");
            check(onText.contains(
                      QStringLiteral("9f2c1b7a-6a4e-4f21-9a0d-2b7c5e1f8a34")),
                  "remote card: the identity row names the id the relay will "
                  "see");
            check(onText.contains(QStringLiteral("free app, paid relay")),
                  "remote card: the paid tier boundary is stated on the card");
            check(onText.contains(
                      QStringLiteral("system certificate store")),
                  "remote card: the card states which trust anchor is used");

            RemoteReportState freshCard;
            hud.setRemoteInfo(remoteInfoFor(cardOn, freshCard, 0));
            check(cardText().contains(QStringLiteral(">last<"))
                      && cardText().contains(QStringLiteral("never")),
                  "remote card: a reporter that has not delivered says never");

            RemoteReportState refusedCard;
            refusedCard.stopped = true;
            refusedCard.lastClass = RemoteClass::Auth;
            refusedCard.lastStatus = 401;
            hud.setRemoteInfo(remoteInfoFor(cardOn, refusedCard, 0));
            check(cardText().contains(QStringLiteral("refused: 401")),
                  "remote card: a revoked token reads as a refusal");

            // Leave the delivered state in place: the COPY REPORT check below
            // asserts the reporter line the diagnostic bundle carries.
            hud.setRemoteInfo(remoteInfoFor(cardOn, cardState,
                                            cardState.lastOkMs, cardIdentity));
        }

        auto *copyReport = static_cast<QPushButton *>(nullptr);
        for (QPushButton *button : hud.findChildren<QPushButton *>()) {
            if (button->text() == QStringLiteral("COPY REPORT")) {
                copyReport = button;
            }
        }
        check(copyReport != nullptr, "settings: COPY REPORT button exists");
        if (copyReport != nullptr) {
            copyReport->click();
            const QString report = QGuiApplication::clipboard()->text();
            check(report.contains(QStringLiteral("crowsnest 9.9.9-test"))
                      && report.contains(QStringLiteral("/tmp/crowsnest.conf"))
                      && report.contains(QStringLiteral("monitors"))
                      && report.contains(QStringLiteral("refresh")),
                  "settings: COPY REPORT copies the diagnostic report");
            check(report.contains(QStringLiteral("remote"))
                      && report.contains(QStringLiteral("spooled")),
                  "settings: the copied report carries the reporter and its "
                  "spool");
            check(copyReport->text() == QStringLiteral("COPIED"),
                  "settings: COPY REPORT confirms the copy");
        }

        moreButton2->click();
        check(!hud.isExpanded() && panel->isHidden(),
              "LESS collapses the overlay in place");
        check(moreButton2->text() == QStringLiteral("CONSOLE"),
              "COLLAPSE -> CONSOLE");
    }

    // ---- M78 process verbs ----
    {
        auto *panel = hud.findChild<DashboardPanel *>();
        auto *procs = hud.findChild<QTreeWidget *>(QStringLiteral("ddProcs"));
        auto *status =
            hud.findChild<QLabel *>(QStringLiteral("ddActionStatus"));
        check(panel != nullptr && procs != nullptr && status != nullptr,
              "actions: processes page exposes the tree and a status line");

        DisplaySnapshot snap;
        snap.appName = QStringLiteral("probe");
        snap.pid = QStringLiteral("4242");
        ProcessRow row;
        row.pid = 4242;
        row.name = QStringLiteral("worker");
        row.depth = 0;
        snap.processes.append(row);
        hud.setSnapshot(snap);

        check(procs->topLevelItemCount() == 1,
              "actions: the process tree has the fixture row");

        auto *term = static_cast<QPushButton *>(nullptr);
        auto *niceUp = static_cast<QPushButton *>(nullptr);
        for (QPushButton *button : panel->findChildren<QPushButton *>()) {
            if (button->text() == QStringLiteral("TERM")) {
                term = button;
            } else if (button->text() == QStringLiteral("NICE +5")) {
                niceUp = button;
            }
        }
        check(term != nullptr && niceUp != nullptr,
              "actions: TERM and NICE +5 buttons exist");

        QList<ProcessAction> emitted;
        QObject::connect(panel, &DashboardPanel::processActionRequested,
                         panel, [&emitted](const ProcessAction &action) {
                             emitted.append(action);
                         });

        const PlatformCapabilities caps = systemBackend().capabilities();
        if (caps.processSignals && term != nullptr) {
            term->click();
            check(emitted.isEmpty()
                      && status->text().contains(QStringLiteral("select")),
                  "actions: TERM without a target states it plainly");

            procs->setCurrentItem(procs->topLevelItem(0));
            term->click();
            check(emitted.isEmpty()
                      && status->text().startsWith(QStringLiteral("confirm:")),
                  "actions: the first TERM press only asks for confirmation");

            term->click();
            check(emitted.size() == 1,
                  "actions: the second TERM press emits the action");
            if (emitted.size() == 1) {
                const ProcessAction action = emitted.at(0);
                check(action.pid == 4242
                          && action.signal == ProcessSignal::Term
                          && action.name == QStringLiteral("worker"),
                      "actions: the emitted TERM carries pid, name and signal");
            }

            emitted.clear();
            if (niceUp->isEnabled()) {
                niceUp->click();
                check(emitted.size() == 1,
                      "actions: NICE +5 emits immediately");
                if (emitted.size() == 1) {
                    const ProcessAction action = emitted.at(0);
                    check(action.kind == ProcessActionKind::Renice
                              && action.niceValue == 5 && action.relative,
                          "actions: NICE +5 is a relative renice of 5");
                }
            } else {
                check(!caps.processRenice,
                      "actions: NICE is disabled only where renice is absent");
            }
        }

        // The selection must survive a tree rebuild (the sampler replaces
        // every item once per tick).
        procs->setCurrentItem(procs->topLevelItem(0));
        hud.setSnapshot(snap);
        check(procs->currentItem() != nullptr
                  && procs->currentItem()->data(0, Qt::UserRole).toInt() == 4242,
              "actions: the selected pid survives a repopulate");

        panel->setActionStatus(QStringLiteral("SIGTERM worker (4242) ok"),
                               true);
        check(status->text().contains(QStringLiteral("worker")),
              "actions: the status line renders a result");
    }

    {
        std::fprintf(stderr, "[test] overlay block 1 (click control)\n");
        // M80: the click-through control must exist and must never claim a
        // mode the session cannot honour.
        auto *clickButton =
            hud.findChild<QPushButton *>(QStringLiteral("clickButton"));
        check(clickButton != nullptr
                  && clickButton->text() == QStringLiteral("CLICK-THRU"),
              "overlay: the CLICK-THRU control sits in the footer");

        if (clickButton != nullptr) {
            hud.show();
            clickButton->click();
            const OverlayState state = hud.overlayState();
            check(!state.clickThrough,
                  "overlay: click-through is refused when no window server "
                  "can honour it");
            check(clickButton->text() == QStringLiteral("CLICK-THRU"),
                  "overlay: a refused click-through leaves the control off");
            check(!state.note.isEmpty(),
                  "overlay: the refusal states the reason");
            hud.hide();
        }
    }

    {
        std::fprintf(stderr, "[test] overlay block 2 (restore + persist)\n");
        // The saved rectangle is restored on show, clamped to a live screen
        // and written back with the mode when the layout changes.
        QTemporaryDir overlayDir;
        const QString overlayPath = overlayDir.filePath(QStringLiteral("config.ini"));

        HudWindow window;
        OverlayConfig saved;
        saved.x = 120;
        saved.y = 90;
        saved.width = 820;
        saved.height = 560;
        window.setOverlayConfig(saved, overlayPath);
        window.show();
        QCoreApplication::processEvents();

        bool onScreen = false;
        for (const QScreen *screen : QGuiApplication::screens()) {
            if (screen->availableGeometry().contains(window.frameGeometry())) {
                onScreen = true;
            }
        }
        check(window.x() == 120 && window.y() == 90,
              "overlay: a saved position is restored on show");
        check(onScreen || QGuiApplication::screens().isEmpty(),
              "overlay: the restored window lands on a live screen");

        auto *expand =
            window.findChild<QPushButton *>(QStringLiteral("moreButton"));
        if (expand != nullptr) {
            expand->click();
            QCoreApplication::processEvents();
        }
        check(expand != nullptr && window.isExpanded(),
              "overlay: MORE expands the console before the size is saved");

        // The size is persisted from the window's own resize signal after a
        // short debounce, and the layout may grow the frame after the resize
        // we asked for, so read the file once it agrees with the window.
        int persistedX = -1;
        int persistedY = -1;
        int persistedW = -1;
        int persistedH = -1;
        bool persistedMode = false;
        QElapsedTimer persistClock;
        persistClock.start();
        while (persistClock.elapsed() < 2000) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
            QThread::msleep(20);
            QSettings probe(overlayPath, QSettings::IniFormat);
            persistedX =
                probe.value(QStringLiteral("overlay/x")).toString().toInt();
            persistedY =
                probe.value(QStringLiteral("overlay/y")).toString().toInt();
            persistedW =
                probe.value(QStringLiteral("overlay/width")).toString().toInt();
            persistedH =
                probe.value(QStringLiteral("overlay/height")).toString().toInt();
            persistedMode =
                probe.value(QStringLiteral("overlay/click_through")).toBool();
            if (persistedX == window.x() && persistedY == window.y()
                && persistedW == window.width()
                && persistedH == window.height()) {
                break;
            }
        }
        if (persistedW != window.width() || persistedH != window.height()) {
            std::printf("  (persisted %dx%d at %d,%d, window %dx%d at %d,%d)\n",
                        persistedW, persistedH, persistedX, persistedY,
                        window.width(), window.height(), window.x(), window.y());
        }

        check(persistedX == window.x() && persistedY == window.y(),
              "overlay: the position is persisted to the config file");
        check(persistedW == window.width() && persistedH == window.height(),
              "overlay: the expanded size is persisted too");
        check(!persistedMode,
              "overlay: the persisted mode matches the refused state");

        QString overlayLine;
        auto *settingsGeneral =
            window.findChild<QLabel *>(QStringLiteral("ddSettingsInfo"));
        if (settingsGeneral != nullptr) {
            for (QLabel *label : window.findChildren<QLabel *>(
                     QStringLiteral("ddSettingsInfo"))) {
                if (label->text().contains(QStringLiteral("overlay&nbsp;"))) {
                    overlayLine = label->text();
                }
            }
        }
        check(overlayLine.contains(QStringLiteral("overlay&nbsp;"))
                  && overlayLine.contains(QStringLiteral("overlay:")),
              "overlay: the settings card states the live overlay state");
        window.hide();
    }

    {
        std::fprintf(stderr, "[test] overlay block 3 (off-screen rescue)\n");
        // A monitor can vanish (or the frame be dragged past the last edge):
        // the 1 s watch pulls the HUD back instead of leaving it unreachable.
        HudWindow window;
        window.setOverlayConfig(OverlayConfig{}, QString());
        window.show();
        QCoreApplication::processEvents();
        window.move(9000, 9000);

        QElapsedTimer clock;
        clock.start();
        while (window.x() == 9000 && clock.elapsed() < 3000) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
            QThread::msleep(20);
        }

        bool reachable = false;
        for (const QScreen *screen : QGuiApplication::screens()) {
            if (screen->availableGeometry().intersects(window.frameGeometry())) {
                reachable = true;
            }
        }
        check(window.x() != 9000 && reachable,
              "overlay: a frame dragged off every screen is pulled back");
        window.hide();
    }

    {
        // End to end: a monitor breach becomes one event, and a chart tick
        // exists for it.
        QList<AlertRule> hotRules = defaultAlertRules();
        for (AlertRule &rule : hotRules) {
            if (rule.id == QStringLiteral("app_cpu")) {
                rule.threshold = 5.0;
                rule.sustained = 1;
            }
        }
        hud.setMonitors(hotRules);
        DisplaySnapshot warmSnap = withProcs;
        warmSnap.cpuPercent = 42.0;
        warmSnap.cpuValid = true;
        hud.setSnapshot(warmSnap);
        hud.setSnapshot(warmSnap);
        bool sawBreach = false;
        for (const TimelineEvent &event : hud.timelineEvents()) {
            if (event.kind == TimelineKind::Alert
                && event.subject == QStringLiteral("monitor:app_cpu")
                && event.severity == TimelineSeverity::Error) {
                sawBreach = true;
            }
        }
        check(sawBreach,
              "a monitor breach lands in the event stream as one event");
        int breachMarkers = 0;
        for (TimeseriesChart *chart : hud.findChildren<TimeseriesChart *>()) {
            breachMarkers += chart->eventCount() > 0 ? 1 : 0;
        }
        check(breachMarkers > 0,
              "the breach tick reaches a chart");
        hud.setMonitors(defaultAlertRules());
        for (int i = 0; i < 3; ++i) {
            hud.setSnapshot(withProcs);
        }
    }

    {
        // The marker hit test: a click anywhere over the tick reports the
        // instant it stands for, and a click away from it reports nothing.
        TimeseriesChart chart;
        chart.resize(420, 150);
        chart.show();
        for (int i = 0; i < 24; ++i) {
            chart.push(10.0 + i);
        }
        QList<qint64> hits;
        QObject::connect(&chart, &TimeseriesChart::eventActivated,
                         [&hits](qint64 atMs) { hits.append(atMs); });
        const qint64 markMs = QDateTime::currentMSecsSinceEpoch();
        QList<ChartEvent> ticks;
        ChartEvent tick;
        tick.atMs = markMs;
        tick.severity = 3;
        tick.label = QStringLiteral("error alert - Focused app CPU high");
        ticks.append(tick);
        chart.setEvents(ticks);
        QApplication::processEvents();
        check(chart.eventCount() == 1 && chart.lastSampleMs() > 0,
              "a chart keeps its event ticks and its own sample clock");

        auto clickAt = [&chart](int x, int y) {
            QMouseEvent press(QEvent::MouseButtonPress, QPointF(x, y),
                              chart.mapToGlobal(QPoint(x, y)), Qt::LeftButton,
                              Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(&chart, &press);
        };
        const int probeY = chart.height() - 40;
        for (int x = 0; x < chart.width() && hits.isEmpty(); ++x) {
            clickAt(x, probeY);
        }
        check(hits.size() == 1 && hits.first() == markMs,
              "clicking a chart tick reports the instant it stands for");
    }

    {
        // A chart tick reaches the HUD, which rows the console on the
        // timeline and narrows it to the window around that instant.
        auto *railNow = hud.findChild<QListWidget *>(QStringLiteral("ddRail"));
        TimeseriesChart *marked = nullptr;
        for (TimeseriesChart *chart :
             hud.findChildren<TimeseriesChart *>()) {
            if (chart->eventCount() > 0) {
                marked = chart;
                break;
            }
        }
        check(railNow != nullptr && marked != nullptr,
              "the console charts carry the event ticks");
        if (railNow != nullptr && marked != nullptr) {
            int timelineRow = -1;
            for (int i = 0; i < railNow->count(); ++i) {
                if (railNow->item(i)->text() == QStringLiteral("Timeline")) {
                    timelineRow = i;
                }
            }
            railNow->setCurrentRow(0);
            const qint64 at = marked->events().first().atMs;
            marked->eventActivated(at);
            QApplication::processEvents();
            auto *window = hud.findChild<QLabel *>(QStringLiteral("ddTlWindow"));
            auto *clear = hud.findChild<QPushButton *>(QStringLiteral("ddTlClear"));
            check(timelineRow >= 0 && railNow->currentRow() == timelineRow,
                  "clicking a chart tick opens the timeline page");
            check(window != nullptr && !window->isHidden()
                      && clear != nullptr && !clear->isHidden(),
                  "the click narrows the timeline to a window");
            if (clear != nullptr) {
                clear->click();
            }
            QApplication::processEvents();
            check(window != nullptr && window->isHidden(),
                  "clearing the window returns the stream to everything");
            railNow->setCurrentRow(0);
        }
    }

    // --- remote reporter (M97): the console hands the reporter one envelope
    {
        HudWindow reporter;
        int emitted = 0;
        RemoteEnvelope seen;
        QObject::connect(&reporter, &HudWindow::remoteEnvelopeReady,
                         &reporter, [&](const RemoteEnvelope &envelope) {
                             ++emitted;
                             seen = envelope;
                         });

        RemoteOptions off;
        off.url = QStringLiteral("relay.example.test");
        off.token = QStringLiteral("tok");
        off.machineId = QStringLiteral("machine-9");
        reporter.setRemoteConfig(off, QStringLiteral("0.11.2"),
                                 QStringLiteral("linux/x86_64"));
        DisplaySnapshot warm = makeSnapshot("alpha", "123", "17%", "8 MB", "OK");
        warm.hostAvailable = true;
        warm.hostCpuPercent = 12.5;
        reporter.setSnapshot(warm);
        check(emitted == 0,
              "remote reporter: the off switch builds no envelope");

        RemoteOptions noId = off;
        noId.enabled = true;
        noId.machineId.clear();
        reporter.setRemoteConfig(noId, QStringLiteral("0.11.2"),
                                 QStringLiteral("linux/x86_64"));
        reporter.setSnapshot(warm);
        check(emitted == 0,
              "remote reporter: a machine with no id is never reported");

        RemoteOptions on = off;
        on.enabled = true;
        reporter.setRemoteConfig(on, QStringLiteral("0.11.2"),
                                 QStringLiteral("linux/x86_64"));
        DisplaySnapshot real = makeSnapshot("alpha", "123", "17%", "8 MB", "OK");
        real.hostAvailable = true;
        real.hostCpuPercent = 12.5;
        real.hostLoad1 = 0.75;
        real.hostMemTotalKb = 16000000;
        real.hostMemAvailableKb = 8000000;
        reporter.setSnapshot(real);
        check(emitted == 1 && seen.schema == kRemoteSchemaVersion
                  && seen.machine.id == QStringLiteral("machine-9")
                  && seen.machine.version == QStringLiteral("0.11.2")
                  && seen.sample.hostReady && seen.sample.hostCpu > 12.0
                  && seen.sample.appName == QStringLiteral("alpha"),
              "remote reporter: an enabled console hands over one built envelope");
        QJsonObject wire = remoteEnvelopeObject(seen);
        check(remotePrivacyOffenders(wire).isEmpty(),
              "remote reporter: what the console hands over carries no private key");
    }

    // The process tree is the most expensive per-tick rebuild; it is only
    // refreshed while its own page is on screen, and a page switch repopulates
    // it from the last sample instead of leaving it empty until the next tick.
    {
        DashboardPanel panel;
        panel.resize(1000, 700);
        panel.show();
        QCoreApplication::processEvents();
        panel.setSnapshot(withProcs);
        auto *rail = panel.findChild<QListWidget *>(QStringLiteral("ddRail"));
        auto *tree = panel.findChild<QTreeWidget *>(QStringLiteral("ddProcs"));
        check(rail != nullptr && tree != nullptr,
              "process page widgets exist");
        check(tree != nullptr && tree->topLevelItemCount() == 0,
              "process tree is not rebuilt while its page is hidden");
        if (rail != nullptr && tree != nullptr) {
            rail->setCurrentRow(5);
            QCoreApplication::processEvents();
            check(tree->topLevelItemCount() == 1,
                  "switching to the process page populates the tree");
            check(tree->topLevelItem(0) != nullptr
                      && tree->topLevelItem(0)->childCount() == 1,
                  "switching populates the nested rows too");
        }
        panel.hide();

        // A hidden panel (tests, before the first show) keeps the old
        // unconditional behaviour.
        DashboardPanel hiddenPanel;
        hiddenPanel.setSnapshot(withProcs);
        auto *hiddenTree =
            hiddenPanel.findChild<QTreeWidget *>(QStringLiteral("ddProcs"));
        check(hiddenTree != nullptr && hiddenTree->topLevelItemCount() == 1,
              "a hidden panel still populates the process tree");
    }

    std::printf("%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
