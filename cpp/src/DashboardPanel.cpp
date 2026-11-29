#include "DashboardPanel.h"

#include "WallpaperArt.h"

#include "Theme.h"
#include "platform/PlatformFactory.h"

#include "CostModel.h"
#include "CloudFleetSource.h"
#include "HistoryLog.h"
#include "LogParser.h"
#include "MemoryFormat.h"
#include "ProcessNetStatus.h"
#include "SensitiveStatus.h"
#include "Sparkline.h"
#include "TimeseriesChart.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QColor>
#include <QIcon>
#include <QButtonGroup>
#include <QToolButton>
#include <QColorDialog>
#include <QFileDialog>
#include <QDateTime>
#include <QFont>
#include <QFontMetrics>
#include <QFrame>
#include <QGridLayout>
#include <QHash>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QSignalBlocker>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSlider>
#include <QTimer>
#include <QStackedWidget>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>

#include <algorithm>

namespace {

QList<ChartBand> chartBandsFrom(const QList<MonitorBand> &bands) {
    QList<ChartBand> chartBands;
    for (const MonitorBand &band : bands) {
        ChartBand chartBand;
        chartBand.value = band.value;
        chartBand.above = band.above;
        chartBand.label = bandLabelText(band);
        chartBand.color = QColor(band.state == QStringLiteral("Error")
                                     ? ui_theme::crit()
                                     : band.state == QStringLiteral("Warning")
                                           ? ui_theme::warn()
                                           : ui_theme::ok());
        chartBands.append(chartBand);
    }
    return chartBands;
}

QFont panelTitleFont() {
    QFont font;
    font.setPointSize(9);
    font.setWeight(QFont::DemiBold);
    font.setLetterSpacing(QFont::AbsoluteSpacing, 1.2);
    return font;
}

QFont monoFont(int size, bool bold = false) {
    QFont font;
    font.setStyleHint(QFont::Monospace);
    font.setFamily(QStringLiteral("monospace"));
    font.setPointSize(size);
    font.setBold(bold);
    return font;
}

// The console reads like the field manual on the site: a serif display face
// for page titles and the figures a reader should see first, monospace for
// labels and data, sans for prose. System families only - no bundled fonts,
// the same rule the relay follows.
QFont displayFont(int size, bool bold = false) {
    QFont font;
    font.setStyleHint(QFont::Serif);
    font.setFamilies({QStringLiteral("Iowan Old Style"),
                      QStringLiteral("Palatino Linotype"),
                      QStringLiteral("Georgia"),
                      QStringLiteral("DejaVu Serif"),
                      QStringLiteral("Liberation Serif"),
                      QStringLiteral("Times New Roman")});
    font.setPointSize(size);
    font.setWeight(bold ? QFont::DemiBold : QFont::Normal);
    return font;
}

// One line under the page title: what question this page answers. The map is
// deliberately short - a note that needs a sentence is a page that has not
// decided what it is for.
QString pageNoteText(const QString &name) {
    static const QHash<QString, QString> notes = {
        {QStringLiteral("Overview"), QStringLiteral("the focused app and the host under it, in one breath")},
        {QStringLiteral("Metrics"), QStringLiteral("what the DogStatsD receiver has taken in")},
        {QStringLiteral("Alerts"), QStringLiteral("every rule's current state and the silences over them")},
        {QStringLiteral("Incidents"), QStringLiteral("what is open, who owns it, and how it got there")},
        {QStringLiteral("SLO"), QStringLiteral("the availability target and the budget left")},
        {QStringLiteral("Processes"), QStringLiteral("who is running, and what each one costs")},
        {QStringLiteral("Memory"), QStringLiteral("the host's memory and the focused app's share")},
        {QStringLiteral("Disks"), QStringLiteral("device throughput, queueing and the top block consumers")},
        {QStringLiteral("GPU"), QStringLiteral("device utilisation and the clients holding it")},
        {QStringLiteral("Sensors"), QStringLiteral("temperatures, fans, power and the battery")},
        {QStringLiteral("Host"), QStringLiteral("the machine: platform, limits, filesystems, network")},
        {QStringLiteral("Network"), QStringLiteral("sockets, throughput and TCP health")},
        {QStringLiteral("Network Path"), QStringLiteral("the route to each target, hop by hop")},
        {QStringLiteral("Containers"), QStringLiteral("the local Docker engine and its workloads")},
        {QStringLiteral("Kubernetes"), QStringLiteral("the cluster this kubeconfig points at")},
        {QStringLiteral("Services"), QStringLiteral("systemd units: running, failed, restarted")},
        {QStringLiteral("Logs"), QStringLiteral("the journal, parsed and scanned for secrets")},
        {QStringLiteral("Errors"), QStringLiteral("repeated failures grouped by shape")},
        {QStringLiteral("Dependencies"), QStringLiteral("the libraries the focused app has loaded")},
        {QStringLiteral("Software"), QStringLiteral("installed packages and where they came from")},
        {QStringLiteral("Endpoints"), QStringLiteral("what this machine is listening on, and to whom")},
        {QStringLiteral("Synthetic"), QStringLiteral("probes that leave the box and come back")},
        {QStringLiteral("Instrumentation"), QStringLiteral("what this app already reports to, if anything")},
        {QStringLiteral("Integrations"), QStringLiteral("every source this build can read, and what it is doing here")},
        {QStringLiteral("Traces"), QStringLiteral("spans received over OTLP and the service map")},
        {QStringLiteral("Profiles"), QStringLiteral("where the focused app's threads spend time")},
        {QStringLiteral("Databases"), QStringLiteral("PostgreSQL activity on the databases it can reach")},
        {QStringLiteral("Security"), QStringLiteral("sandbox exposure, findings, threats and file changes")},
        {QStringLiteral("History"), QStringLiteral("the on-disk ring, rewindable")},
        {QStringLiteral("Timeline"), QStringLiteral("what changed, in order, with the chart ticks")},
        {QStringLiteral("Cost"), QStringLiteral("what the cluster's requests cost at your rates")},
        {QStringLiteral("Cloud"), QStringLiteral("the account around this instance: inventory and spend")},
        {QStringLiteral("Fleet"), QStringLiteral("the peers this machine polls")},
        {QStringLiteral("Team"), QStringLiteral("the relay's fleet, incidents and checks")},
        {QStringLiteral("Settings"), QStringLiteral("what is collected, and what leaves the machine")},
    };
    return notes.value(name);
}

QString formatRate(double bytesPerSec) {
    const double kb = bytesPerSec / 1024.0;
    if (kb < 1024.0) {
        return QStringLiteral("%1 KB/s").arg(qRound(kb));
    }
    const double mb = kb / 1024.0;
    if (mb < 1024.0) {
        return QStringLiteral("%1 MB/s").arg(mb, 0, 'f', 1);
    }
    return QStringLiteral("%1 GB/s").arg(mb / 1024.0, 0, 'f', 2);
}

QString statusColor(const QString &status) {
    if (status == QStringLiteral("HIGH CPU")) {
        return ui_theme::crit();
    }
    if (status == QStringLiteral("WARN")) {
        return ui_theme::warn();
    }
    if (status == QStringLiteral("OK")) {
        return ui_theme::ok();
    }
    return ui_theme::dim();
}

QLabel *makeTitle(const QString &text, QWidget *parent) {
    auto *label = new QLabel(text, parent);
    label->setObjectName(QStringLiteral("ddCardTitle"));
    label->setFont(panelTitleFont());
    return label;
}

QFrame *makeCard(const QString &title, QWidget *content, QWidget *parent,
                  bool stretch = true) {
    auto *card = new QFrame(parent);
    card->setObjectName(QStringLiteral("ddCard"));
    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(14, 12, 14, 14);
    layout->setSpacing(10);
    layout->addWidget(makeTitle(title, card));
    if (auto *label = qobject_cast<QLabel *>(content)) {
        label->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    }
    // Only a chart grows. A table card that stretches reserves empty rows
    // below its last one, which reads as missing data (reported on the Cloud
    // page: three cards with 100+ px of blank space).
    layout->addWidget(content, stretch ? 1 : 0);
    return card;
}

// A small table's height is its rows, not the card's: Qt's own metrics decide
// it, so it follows the platform font and the row count instead of a guessed
// pixel number. Past `maxRows` the table scrolls at that height; an empty
// table still shows its header plus one placeholder row rather than a void.
void fitTableHeight(QTreeWidget *table, int maxRows = 10) {
    if (table == nullptr) {
        return;
    }
    const int rows = qMax(1, table->topLevelItemCount());
    const int shown = qMin(rows, qMax(1, maxRows));
    const int rowHeight =
        table->sizeHintForRow(0) > 0 ? table->sizeHintForRow(0) : 22;
    int header = 24;
    if (table->header() != nullptr) {
        header = qMax(header, table->header()->sizeHint().height());
    }
    table->setFixedHeight(header + shown * rowHeight
                          + 2 * table->frameWidth() + 2);
    table->setVerticalScrollBarPolicy(rows > maxRows
                                          ? Qt::ScrollBarAsNeeded
                                          : Qt::ScrollBarAlwaysOff);
}

// A card whose body can be folded away, with a one-line summary that stays
// visible. Grafana's row contract is the reference (REA: `RowPanel.collapsed`
// - "Whether this row should be collapsed or not.", `json:"collapsed,omitempty"`;
// the docs' own advice is "displays should fit without scrolling (1-2
// screens); analysis dashboards can be longer with collapsible rows"). Used
// for reference text read once, never for a value somebody watches.
QFrame *makeCollapsibleCard(const QString &title, QWidget *content,
                            const QString &summary, QWidget *parent,
                            bool expanded = false) {
    auto *card = new QFrame(parent);
    card->setObjectName(QStringLiteral("ddCard"));
    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(14, 10, 14, 12);
    layout->setSpacing(8);
    auto *head = new QHBoxLayout;
    head->setSpacing(6);
    auto *toggle = new QToolButton(card);
    toggle->setObjectName(QStringLiteral("ddDisclosure"));
    toggle->setCheckable(true);
    toggle->setChecked(expanded);
    toggle->setArrowType(expanded ? Qt::DownArrow : Qt::RightArrow);
    toggle->setAutoRaise(true);
    // Reachable, not decoration: a disclosure that only answers the mouse
    // hides reference text from a keyboard user.
    toggle->setFocusPolicy(Qt::StrongFocus);
    head->addWidget(toggle);
    head->addWidget(makeTitle(title, card), 1);
    layout->addLayout(head);

    auto *summaryLabel = new QLabel(summary, card);
    summaryLabel->setObjectName(QStringLiteral("ddDisclosureSummary"));
    summaryLabel->setFont(monoFont(9));
    summaryLabel->setWordWrap(true);
    summaryLabel->setMinimumWidth(1);
    summaryLabel->setVisible(!expanded);
    layout->addWidget(summaryLabel);
    if (auto *label = qobject_cast<QLabel *>(content)) {
        label->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    }
    content->setVisible(expanded);
    layout->addWidget(content, 0);
    QObject::connect(toggle, &QToolButton::toggled, card,
                     [toggle, content, summaryLabel](bool open) {
                         content->setVisible(open);
                         summaryLabel->setVisible(!open);
                         toggle->setArrowType(open ? Qt::DownArrow
                                                   : Qt::RightArrow);
                     });
    return card;
}

QFrame *makeStatCard(const QString &caption, QWidget *content, QWidget *parent) {
    auto *card = new QFrame(parent);
    card->setObjectName(QStringLiteral("ddStat"));
    auto *title = makeTitle(caption, card);
    title->setFixedHeight(14);
    title->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(14, 11, 14, 12);
    layout->setSpacing(7);
    layout->addWidget(title);
    layout->addWidget(content, 1);
    if (auto *label = qobject_cast<QLabel *>(content)) {
        label->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    }
    return card;
}

// Datadog KPI tile (img3/img4): small caption, huge bold value, delta
// line under the value. Value keeps its existing objectName so external
// assertions keep working.
// The instance detail is a list of blank-line separated groups; split it into
// two halves so it can sit in two columns and stay short without wrapping.
void splitFleetDetail(const QString &text, QString *left, QString *right) {
    const QStringList groups =
        text.split(QStringLiteral("\n\n"), Qt::SkipEmptyParts);
    const int half = (groups.size() + 1) / 2;
    *left = QStringList(groups.mid(0, half)).join(QStringLiteral("\n\n"));
    *right = QStringList(groups.mid(half)).join(QStringLiteral("\n\n"));
}

QFrame *makeTile(const QString &caption, QLabel *value,
                 QLabel **deltaOut, QWidget *parent) {
    auto *card = new QFrame(parent);
    card->setObjectName(QStringLiteral("ddTile"));
    value->setObjectName(value->objectName().isEmpty()
                             ? QStringLiteral("ddTileValue")
                             : value->objectName());
    value->setFont(displayFont(30, true));
    value->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(16, 10, 16, 10);
    layout->setSpacing(4);
    auto *captionLabel = makeTitle(caption, card);
    captionLabel->setFixedHeight(13);
    layout->addWidget(captionLabel);
    layout->addWidget(value, 1);
    if (deltaOut != nullptr) {
        auto *delta = new QLabel(QStringLiteral("--"), card);
        delta->setObjectName(QStringLiteral("ddDelta"));
        delta->setFont(monoFont(9));
        layout->addWidget(delta);
        *deltaOut = delta;
    }
    return card;
}

// Chart panel (img1/img2): bold white title row + expanding plot area.
QFrame *makeChartCard(const QString &title, QWidget *plot, QWidget *parent) {
    auto *card = new QFrame(parent);
    card->setObjectName(QStringLiteral("ddCard"));
    card->setMinimumHeight(168);
    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(14, 10, 10, 6);
    layout->setSpacing(2);
    auto *titleLabel = new QLabel(title, card);
    titleLabel->setObjectName(QStringLiteral("ddChartTitle"));
    titleLabel->setFont(monoFont(9, true));
    layout->addWidget(titleLabel);
    layout->addWidget(plot, 1);
    return card;
}

// Section banner (img4): centered white label on a full-width color
// strip with a chevron at the left edge.
// Tile delta line (Datadog style "▲ 18.6% vs window"): colored by
// direction; upIsBad selects red-on-up (throughput/utilization style)
// vs amber-on-up.
void setDeltaLabel(QLabel *label, const MetricStore &store,
                   double cadenceMs, bool upIsBad) {
    if (label == nullptr) {
        return;
    }
    if (store.size() < 2 || qFuzzyIsNull(store.values().constFirst())) {
        label->setText(QStringLiteral("--"));
        return;
    }
    const double first = store.values().constFirst();
    const double last = store.values().constLast();
    const double pct = (last - first) / qAbs(first) * 100.0;
    const int minutes = std::max(1, static_cast<int>(std::lround(
        (store.size() - 1) * cadenceMs / 60000.0)));
    const QChar arrow = pct >= 0 ? u'\u2191' : u'\u2193';
    const QColor color = pct >= 0
        ? (upIsBad ? QColor(ui_theme::crit()) : QColor(ui_theme::warn()))
        : QColor(ui_theme::ok());
    label->setStyleSheet(QStringLiteral("color: %1;").arg(color.name()));
    label->setText(QStringLiteral("%1 %2%  vs %3 min")
                       .arg(arrow)
                       .arg(qAbs(pct), 0, 'f', 1)
                       .arg(minutes));
}

QWidget *makeBanner(const QString &title, const QString &color,
                    QWidget *parent) {
    // A section head, not a coloured strip. The console used to paint a
    // full-width blue or amber block above every section - 100 of them - which
    // is the single most generic thing a dashboard does. The colour survives
    // only as a 6px dot, so a warning section still reads at a glance while the
    // page keeps its whitespace.
    auto *head = new QFrame(parent);
    head->setObjectName(QStringLiteral("ddSection"));
    auto *outer = new QVBoxLayout(head);
    outer->setContentsMargins(0, 12, 0, 4);
    outer->setSpacing(6);
    auto *row = new QHBoxLayout;
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(8);
    auto *dot = new QFrame(head);
    dot->setObjectName(QStringLiteral("ddSectionDot"));
    dot->setFixedSize(5, 5);
    dot->setStyleSheet(QStringLiteral("background-color: %1; border-radius: 2px;")
                           .arg(color));
    if (color.compare(ui_theme::accent(), Qt::CaseInsensitive) == 0) {
        head->setProperty("accentBanner", true);
    }
    auto *label = new QLabel(title, head);
    label->setObjectName(QStringLiteral("ddSectionTitle"));
    label->setFont(displayFont(13, true));
    row->addWidget(dot, 0, Qt::AlignVCenter);
    row->addWidget(label, 1);
    outer->addLayout(row);
    auto *rule = new QFrame(head);
    rule->setObjectName(QStringLiteral("ddSectionRule"));
    rule->setFixedHeight(1);
    rule->setStyleSheet(QStringLiteral("background-color: %1;").arg(ui_theme::border()));
    outer->addWidget(rule);
    return head;
}

} // namespace

QString DashboardPanel::unsupportedOsText(const QString &surface) const {
    // A surface this OS does not expose is a fact with a cause and, usually, a
    // switch - never a defect to apologise for. Each line says what the reader
    // still has, then the one thing that would lift the gate. "Not supported
    // on this OS" is true and useless; it also reads as an unfinished product
    // to anyone evaluating it.
    if (surface == QLatin1String("tcp")) {
        return QStringLiteral(
                   "%1 keeps per-protocol TCP counters behind root - run "
                   "`sudo crowsnest` for retransmits and resets")
            .arg(m_osName);
    }
    if (surface == QLatin1String("talkers")) {
        return QStringLiteral(
                   "per-process socket accounting is Linux-only - the totals "
                   "on this page are still real");
    }
    if (surface == QLatin1String("processNet")) {
        return QStringLiteral(
                   "per-process sockets are Linux-only - the interface totals "
                   "above still show this machine's real traffic");
    }
    if (surface == QLatin1String("processDisk")) {
        return QStringLiteral(
                   "per-process block i/o is Linux-only - the device totals are "
                   "on the Disks page");
    }
    if (surface == QLatin1String("diskTop")) {
        return QStringLiteral(
                   "no per-process block i/o on %1 - the device totals are on "
                   "the Disks page")
            .arg(m_osName);
    }
    if (surface == QLatin1String("cgroup")) {
        return QStringLiteral(
                   "no cgroups on %1 - limits, OOM counts and pid caps are a "
                   "Linux container surface")
            .arg(m_osName);
    }
    if (surface == QLatin1String("psi")) {
        return QStringLiteral(
                   "no pressure stall information on %1 - PSI is a Linux kernel "
                   "feature; device utilisation above is still real")
            .arg(m_osName);
    }
    if (surface == QLatin1String("security")) {
        return QStringLiteral(
                   "no namespaces on %1 - the exposure grade reads Linux "
                   "sandbox state, so it has nothing to score here")
            .arg(m_osName);
    }
    if (surface == QLatin1String("kernel")) {
        return QStringLiteral(
                   "kernel limits are a Linux /proc surface - fd table, "
                   "scheduler and overcommit live there");
    }
    if (surface == QLatin1String("sbom")) {
        return QStringLiteral(
                   "no package database on %1 - loaded libraries still resolve "
                   "under Dependencies")
            .arg(m_osName);
    }
    if (surface == QLatin1String("journal")) {
        return QStringLiteral(
                   "no journald on %1 - Crowsnest reads the OS log store instead, "
                   "so the cards below still fill")
            .arg(m_osName);
    }
    if (surface == QLatin1String("sensors")) {
        return QStringLiteral(
                   "no hwmon on %1 - temperatures, fans and power come from the "
                   "platform's own sensors, which this machine does not publish")
            .arg(m_osName);
    }
    if (surface == QLatin1String("gpu")) {
        return QStringLiteral(
                   "no GPU counter found on %1 - install the vendor tool for "
                   "device utilisation and VRAM")
            .arg(m_osName);
    }
    if (surface == QLatin1String("gpuProcess")) {
        return QStringLiteral(
                   "per-process GPU needs a driver counter - the device totals "
                   "above are still real");
    }
    if (surface == QLatin1String("actions")) {
        return QStringLiteral(
                   "this OS allows terminate only - renice, io priority, oom "
                   "score and pause are Linux-only");
    }
    if (surface == QLatin1String("fim")) {
        return QStringLiteral(
                   "no paths to watch yet - set [fim] paths= to the directories "
                   "that matter and changes land here");
    }
    return QStringLiteral(
               "%1 does not publish this surface - the rest of the page is "
               "still live")
        .arg(m_osName);
}

DashboardPanel::DashboardPanel(QWidget *parent)
    : QWidget(parent) {
    setObjectName(QStringLiteral("ddRoot"));
    qRegisterMetaType<ProcessAction>("ProcessAction");

    const PlatformCapabilities osCaps = systemBackend().capabilities();
    m_osTcpCounters = osCaps.tcpCounters;
    m_osCgroups = osCaps.cgroups;
    m_osPsi = osCaps.psi;
    m_osJournal = osCaps.journal;
    m_osDpkgSbom = osCaps.sbom;
    m_osFim = osCaps.fim;
    m_osSecurity = osCaps.namespaces;
    m_osProcessNet = osCaps.perProcessNet;
    m_osProcessDisk = osCaps.perProcessDisk;
    m_osProcessDiskScan = osCaps.perProcessDiskScan;
    m_osGpu = osCaps.gpu;
    m_osGpuClients = osCaps.gpuClients;
    m_osGpuProcess = osCaps.gpuProcessData;
    m_osSensors = osCaps.sensors;
    m_osBattery = osCaps.battery;
    m_osProcessSignals = osCaps.processSignals;
    m_osProcessRenice = osCaps.processRenice;
    m_osProcessIonice = osCaps.processIonice;
    m_osProcessOomScore = osCaps.processOomScore;
    m_osProcessPause = osCaps.processPause;
    m_osName = systemBackend().platformName();

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto *topbar = new QFrame(this);
    topbar->setObjectName(QStringLiteral("ddTopbar"));
    auto *topLayout = new QHBoxLayout(topbar);
    topLayout->setContentsMargins(16, 10, 12, 10);
    topLayout->setSpacing(10);

    auto *chip = new QLabel(QStringLiteral("CROWSNEST"), topbar);
    chip->setObjectName(QStringLiteral("ddChip"));
    chip->setFont(panelTitleFont());

    m_appValue = new QLabel(QStringLiteral("--"), topbar);
    m_appValue->setObjectName(QStringLiteral("ddApp"));
    m_appValue->setFont(monoFont(13, true));

    m_pidValue = new QLabel(QStringLiteral("pid --"), topbar);
    m_pidValue->setObjectName(QStringLiteral("ddPid"));
    m_pidValue->setFont(monoFont(9));

    m_statusValue = new QLabel(QStringLiteral("IDLE"), topbar);
    m_statusValue->setObjectName(QStringLiteral("ddStatus"));
    m_statusValue->setFont(panelTitleFont());

    auto *collapse = new QPushButton(QStringLiteral("COLLAPSE"), topbar);
    collapse->setObjectName(QStringLiteral("ddCollapse"));
    collapse->setCursor(Qt::PointingHandCursor);
    collapse->setFocusPolicy(Qt::NoFocus);
    connect(collapse, &QPushButton::clicked, this,
            &DashboardPanel::collapseRequested);

    m_timeChip = new QLabel(QStringLiteral("Past 2 s"), topbar);
    m_timeChip->setObjectName(QStringLiteral("ddTimechip"));
    m_timeChip->setFont(monoFont(9));

    m_pause = new QPushButton(QStringLiteral("PAUSE"), topbar);
    m_pause->setObjectName(QStringLiteral("ddPause"));
    m_pause->setCursor(Qt::PointingHandCursor);
    m_pause->setFocusPolicy(Qt::NoFocus);
    connect(m_pause, &QPushButton::clicked, this, [this] {
        m_chartsPaused = !m_chartsPaused;
        if (m_pause != nullptr) {
            m_pause->setText(m_chartsPaused ? QStringLiteral("RESUME")
                                            : QStringLiteral("PAUSE"));
        }
        for (TimeseriesChart *chart : {m_chartCpu, m_chartMem, m_chartProc,
                                       m_chartHostCpu, m_chartHostMem,
                                       m_chartLoad, m_chartNet, m_chartDisk,
                                       m_chartDiskUtil}) {
            if (chart != nullptr) {
                chart->setPaused(m_chartsPaused);
            }
        }
    });

    topLayout->addWidget(chip);
    topLayout->addSpacing(4);
    topLayout->addWidget(m_appValue);
    topLayout->addWidget(m_pidValue);
    topLayout->addStretch(1);
    topLayout->addWidget(m_timeChip);
    topLayout->addSpacing(4);
    topLayout->addWidget(m_pause);
    topLayout->addWidget(collapse);
    topLayout->addWidget(m_statusValue);
    root->addWidget(topbar);

    auto *body = new QWidget(this);
    auto *bodyLayout = new QHBoxLayout(body);
    bodyLayout->setContentsMargins(0, 0, 0, 0);
    bodyLayout->setSpacing(0);

    m_rail = new QListWidget(body);
    m_rail->setObjectName(QStringLiteral("ddRail"));
    m_rail->setFixedWidth(158);
    m_rail->setFocusPolicy(Qt::NoFocus);
    {
        QFont railFont = monoFont(9);
        railFont.setCapitalization(QFont::AllUppercase);
        railFont.setLetterSpacing(QFont::AbsoluteSpacing, 0.6);
        m_rail->setFont(railFont);
    }
    m_rail->addItems({QStringLiteral("Overview"), QStringLiteral("Metrics"),
                      QStringLiteral("Alerts"), QStringLiteral("Incidents"), QStringLiteral("SLO"),
                      QStringLiteral("Processes"), QStringLiteral("Memory"),
                      QStringLiteral("Disks"),
                      QStringLiteral("GPU"),
                      QStringLiteral("Sensors"),
                      QStringLiteral("Host"),
                      QStringLiteral("Network"),
                      QStringLiteral("Network Path"),
                      QStringLiteral("Containers"), QStringLiteral("Kubernetes"),
                      QStringLiteral("Services"), QStringLiteral("Logs"),
                      QStringLiteral("Errors"), QStringLiteral("Dependencies"),
                      QStringLiteral("Software"),
                      QStringLiteral("Endpoints"),
                      QStringLiteral("Synthetic"),
                      QStringLiteral("Instrumentation"),
                      QStringLiteral("Integrations"),
                      QStringLiteral("Traces"), QStringLiteral("Profiles"),
                      QStringLiteral("Databases"), QStringLiteral("Security"),
                      QStringLiteral("History"), QStringLiteral("Timeline"),
                      QStringLiteral("Cost"),
                      QStringLiteral("Cloud"),
                      QStringLiteral("Fleet"),
                      QStringLiteral("Team"),
                      QStringLiteral("Settings")});
    m_rail->setCurrentRow(0);
    for (int i = 0; i < m_rail->count(); ++i) {
        if (m_rail->item(i)->text() == QStringLiteral("Timeline")) {
            m_tlRowIndex = i;
        }
    }

    auto *content = new QWidget(body);
    auto *contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(0, 0, 0, 0);
    contentLayout->setSpacing(0);
    auto *pageHead = new QWidget(content);
    pageHead->setObjectName(QStringLiteral("ddPageHead"));
    pageHead->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    auto *pageHeadLayout = new QVBoxLayout(pageHead);
    pageHeadLayout->setContentsMargins(18, 14, 18, 8);
    pageHeadLayout->setSpacing(2);
    m_pageTitle = new QLabel(QStringLiteral("Overview"), pageHead);
    m_pageTitle->setObjectName(QStringLiteral("ddPageTitle"));
    m_pageTitle->setFont(displayFont(21));
    m_pageNote = new QLabel(pageNoteText(QStringLiteral("Overview")), pageHead);
    m_pageNote->setObjectName(QStringLiteral("ddPageNote"));
    m_pageNote->setFont(monoFont(9));
    pageHeadLayout->addWidget(m_pageTitle);
    pageHeadLayout->addWidget(m_pageNote);
    auto *pageRule = new QFrame(pageHead);
    pageRule->setObjectName(QStringLiteral("ddPageRule"));
    pageRule->setFixedHeight(1);
    pageRule->setStyleSheet(QStringLiteral("background-color: %1;").arg(ui_theme::border()));
    pageHeadLayout->addSpacing(6);
    pageHeadLayout->addWidget(pageRule);
    contentLayout->addWidget(pageHead);

    m_views = new QStackedWidget(content);
    m_views->setObjectName(QStringLiteral("ddViews"));
    contentLayout->addWidget(m_views, 1);
    m_views->addWidget(buildOverviewView());
    m_views->addWidget(buildMetricsView());
    m_views->addWidget(buildAlertsView());
    m_views->addWidget(buildIncidentsView());
    m_views->addWidget(buildSloView());
    m_processesPageIndex = m_views->addWidget(buildProcessesView());
    m_views->addWidget(buildMemoryView());
    m_views->addWidget(buildDisksView());
    m_views->addWidget(buildGpuView());
    m_views->addWidget(buildSensorsView());
    m_views->addWidget(buildHostView());
    m_views->addWidget(buildNetworkView());
    m_views->addWidget(buildNetworkPathView());
    m_views->addWidget(buildContainersView());
    m_views->addWidget(buildKubernetesView());
    m_views->addWidget(buildServicesView());
    m_views->addWidget(buildLogsView());
    m_views->addWidget(buildErrorsView());
    m_views->addWidget(buildDependenciesView());
    m_views->addWidget(buildSoftwareView());
    m_views->addWidget(buildEndpointsView());
    m_views->addWidget(buildSyntheticView());
    m_views->addWidget(buildInstrumentationView());
    m_views->addWidget(buildIntegrationsView());
    m_views->addWidget(buildTracesView());
    m_views->addWidget(buildProfilesView());
    m_views->addWidget(buildDatabasesView());
    m_views->addWidget(buildSecurityView());
    m_views->addWidget(buildHistoryView());
    m_views->addWidget(buildTimelineView());
    m_views->addWidget(buildCostView());
    m_cloudPageIndex = m_views->addWidget(buildCloudView());
    m_views->addWidget(buildFleetView());
    m_views->addWidget(buildTeamView());
    m_views->addWidget(buildSettingsView());

    connect(m_rail, &QListWidget::currentRowChanged, m_views,
            &QStackedWidget::setCurrentIndex);
    connect(m_rail, &QListWidget::currentRowChanged, this, [this](int row) {
        const QListWidgetItem *item = m_rail != nullptr ? m_rail->item(row)
                                                        : nullptr;
        const QString name = item != nullptr ? item->text() : QString();
        if (m_pageTitle != nullptr) {
            m_pageTitle->setText(name);
        }
        if (m_pageNote != nullptr) {
            m_pageNote->setText(pageNoteText(name));
        }
    });

    // The process tree is rebuilt from the newest sample when its page is the
    // one being watched; switching to it repopulates from the stored rows
    // instead of leaving an empty page until the next tick.
    connect(m_views, &QStackedWidget::currentChanged, this, [this](int index) {
        if (index == m_processesPageIndex && m_procs != nullptr) {
            populateProcessTree(m_lastProcessRows);
        }
        // The account listing is 30 CLI calls; while the Cloud page is open it
        // is polled every minute instead of every ten, and the sampler is told
        // so it can stop doing that the moment the page is left.
        const bool visible = index == m_cloudPageIndex;
        if (visible != m_cloudPageVisible) {
            m_cloudPageVisible = visible;
            emit cloudPageVisibleChanged(visible);
        }
    });

    // "Why did this spike": every live chart carries the event tick overlay;
    // clicking one narrows the timeline to that instant.
    for (TimeseriesChart *chart : findChildren<TimeseriesChart *>()) {
        connect(chart, &TimeseriesChart::eventActivated, this,
                &DashboardPanel::timelineFocusRequested);
    }

    bodyLayout->addWidget(m_rail);
    bodyLayout->addWidget(content, 1);
    root->addWidget(body, 1);

    auto *footer = new QFrame(this);
    footer->setObjectName(QStringLiteral("ddFooter"));
    auto *footerLayout = new QHBoxLayout(footer);
    footerLayout->setContentsMargins(16, 3, 16, 3);
    m_footer = new QLabel(
        QStringLiteral("crowsnest · local collection only · no telemetry · "
                       "◦ All Systems Operational"),
        footer);
    m_footer->setObjectName(QStringLiteral("ddFooterText"));
    m_footer->setFont(monoFont(9));
    m_footer->setAlignment(Qt::AlignCenter);
    footerLayout->addWidget(m_footer, 1);
    root->addWidget(footer);

    setStyleSheet(consoleStyleSheet());
}

QString DashboardPanel::consoleStyleSheet() const {
    return QStringLiteral(
        "#ddRoot { background-color: %BG%; }"
        "#ddScrollContent { background-color: %BG%; }"
        "#ddTopbar { background-color: %RAISED%; border-bottom: 1px solid %BORDER%; }"
        "#ddChip { color: %ACCENT%; font-size: 9px; }"
        "#ddApp { color: %TEXT%; font-size: 13px; }"
        "#ddPid { color: %DIM%; font-size: 9px; }"
        "#ddStatus { color: %OK%; background-color: transparent;"
        "  border: 1px solid %OK%; padding: 2px 10px; border-radius: 2px;"
        "  font-size: 8px; }"
        "#ddCollapse { color: %DIM%; background-color: transparent;"
        "  border: 1px solid %BORDER%; border-radius: 2px; padding: 4px 12px;"
        "  font-size: 9px; }"
        "#ddCollapse:hover { color: %TEXT%; border-color: %MUTED%; }"
        "#ddPause { color: %DIM%; background-color: transparent;"
        "  border: 1px solid %BORDER%; border-radius: 2px; padding: 4px 12px;"
        "  font-size: 9px; }"
        "#ddPause:hover { color: %TEXT%; border-color: %MUTED%; }"
        "#ddTimechip { color: %DIM%; background-color: transparent;"
        "  border: 1px solid %BORDER%; border-radius: 2px; padding: 4px 10px; }"
        "#ddTile { background-color: %SURFACE%; border-radius: 0px; }"
        "#ddDelta { color: %DIM%; }"
        "#ddChartTitle { color: %TEXT%; font-size: 12px; font-weight: 600; }"
        "#ddBanner { border-radius: 0; }"
        "#ddFooter { background-color: %BG%;"
        "  border-top: 1px solid %BORDER%; }"
        "#ddRail { background-color: %RAIL%; border: none;"
        "  border-right: 1px solid %BORDER%; color: %DIM%; outline: none;"
        "  font-size: 11px; }"
        "#ddRail::item { padding: 7px 14px; border-left: 3px solid transparent; }"
        "#ddRail::item:hover { background-color: %HOVER%; color: %TEXT%; }"
        "#ddSettingsNav { background-color: %SURFACE%; border: 1px solid %BORDER%;"
        "  border-radius: 4px; padding: 4px; outline: none; }"
        "#ddSettingsNav::item { color: %MUTED%; padding: 7px 10px;"
        "  border-radius: 3px; font-size: 11px; }"
        "#ddSettingsNav::item:hover { color: %TEXT%; background-color: %HOVER%; }"
        "#ddSettingsNav::item:selected { color: %TEXT%; background-color: %HOVER%;"
        "  border-left: 2px solid %ACCENT%; }"
        "#ddRail::item:selected { background-color: %HOVER%; color: %TEXT%;"
        "  border-left: 3px solid %ACCENT%; }"
        "#ddViews { background-color: %BG%; }"
        "#ddViews QWidget { background-color: transparent; }"
        "#ddPageTitle { color: %TEXT%; }"
        "#ddPageNote { color: %MUTED%; }"
        "#ddSectionTitle { color: %TEXT%; }"
        "#ddCard { background-color: %SURFACE%; border: 1px solid %BORDER%;"
        "  border-radius: 0px; }"
        "#ddStat { background-color: %SURFACE%; border: 1px solid %BORDER%;"
        "  border-radius: 0px; }"
        "#ddCardTitle { color: %MUTED%; font-size: 9px; }"
        "#ddCpu, #ddMem, #ddProcCount, #ddStatusBig, #ddHostCpu, #ddHostMem,"
        " #ddHostDisk, #ddHostNet, #ddHostLoad { color: %TEXT%; }"
        "#ddStatMetrics, #ddStatEvents, #ddStatSvc, #ddAlOpen,"
        " #ddAlResolved, #ddIncOpen, #ddIncResolved { color: %TEXT%; }"
        "#ddMemDetail { color: %DIM%; }"
        "#ddFocusDetail, #ddOpenFiles { color: %DIM%; }"
        "#ddCgroup { color: %DIM%; }"
        "#ddDocker { color: %DIM%; }"
        "#ddListen, #ddStates, #ddIfaces { color: %DIM%; }"
        "#ddProcNetNote, #ddProcDiskNote, #ddProcFilterNote, #ddTalkers,"
        " #ddDiskTopNote,"
        " #ddDiskTop, #ddGpuDevices, #ddGpuProcessNote, #ddHistSummary,"
        " #ddHistDetail, #ddSilenceSummary, #ddSilenceList { color: %MUTED%; }"
        "#ddTalkerSummary { color: %DIM%; }"
        "#ddTlSummary, #ddTlWindow, #ddTlEmpty, #ddTlDetail { color: %MUTED%; }"
        "#ddTlTileEvents, #ddTlTileErrors, #ddTlTileWarnings,"
        " #ddTlTileSubjects { color: %TEXT%; }"
        "#ddTlKind, #ddTlSearch { background-color: %SURFACE%; color: %TEXT%;"
        "  border: 1px solid %BORDER%; border-radius: 2px; padding: 3px 6px;"
        "  font-size: 10px; }"
        "#ddTlClear { color: %DIM%; background-color: transparent;"
        "  border: 1px solid %BORDER%; border-radius: 2px; padding: 3px 10px;"
        "  font-size: 9px; }"
        "#ddTlClear:hover { color: %TEXT%; border-color: %MUTED%; }"
        "#ddTlTable { background-color: transparent; border: none;"
        "  color: %TEXT%; }"
        "#ddTlTable::item { padding: 1px 2px; }"
        "#ddTlTable::item:selected { background-color: %HOVER%;"
        "  color: %TEXT%; }"
        "#ddTlTable QHeaderView::section { background-color: transparent;"
        "  color: %MUTED%; border: none; border-bottom: 1px solid %BORDER%;"
        "  padding: 3px 2px; }"
        "#ddTcpSummary { color: %DIM%; }"
        "#ddTcp { color: %MUTED%; }"
        "#ddSecuritySummary { color: %DIM%; }"
        "#ddSecurity { color: %MUTED%; }"
        "#ddThreats { color: %MUTED%; }"
        "#ddFimSummary { color: %DIM%; }"
        "#ddFim { color: %MUTED%; }"
        "#ddSoftwareSummary { color: %DIM%; }"
        "#ddSoftware { color: %MUTED%; }"
        "#ddPathSummary { color: %DIM%; }"
        "#ddPathTargets { color: %MUTED%; }"
        "#ddStatsdSummary { color: %DIM%; }"
        "#ddStatsd { color: %MUTED%; }"
        "#ddDbmSummary { color: %DIM%; }"
        "#ddDbm { color: %MUTED%; }"
        "#ddDbmStatements { color: %MUTED%; }"
        "#ddWatchdog { color: %DIM%; }"
        "#ddRuntime { color: %MUTED%; }"
        "#ddForecast { color: %MUTED%; }"
        "#ddInsights { color: %MUTED%; }"
        "#ddProfileSummary { color: %DIM%; }"
        "#ddProfileThreads, #ddProfileOffCpu, #ddProfileMemory { color: %MUTED%; }"
        "#ddIncidents { color: %MUTED%; }"
        "#ddTlsSummary { color: %DIM%; }"
        "#ddTls { color: %MUTED%; }"
        "#ddSensitiveSummary { color: %DIM%; }"
        "#ddSensitive { color: %MUTED%; }"
        "#ddSloSli, #ddSloObj, #ddSloBudget, #ddProcProcs, #ddProcThreads,"
        " #ddProcFds, #ddProcLoad { color: %TEXT%; }"
        "#ddDockRun, #ddDockTotal, #ddDockCgMem, #ddKubeTilePods,"
        " #ddKubeTileDeploys, #ddKubeTileCost { color: %TEXT%; }"
        "#ddMemTileTotal, #ddMemTileUsed, #ddMemTileAvail, #ddMemTileRss"
        " { color: %TEXT%; }"
        "#ddGpuTileUtil, #ddGpuTileMem, #ddGpuTileTemp, #ddGpuTileProcs,"
        " #ddSensorTileHot, #ddSensorTileFans, #ddSensorTilePower,"
        " #ddSensorTileBattery,"
        " #ddHistTileSamples, #ddHistTileSpan, #ddHistTileDisk,"
        " #ddHistTileInterval,"
        " #ddDiskTileRead, #ddDiskTileWrite, #ddDiskTileUtil, #ddDiskTilePsi,"
        " #ddHostTileCpu, #ddHostTileLoad, #ddHostTileAvail, #ddHostTileDisk,"
        " #ddNetTileConns, #ddNetTileEstab, #ddNetTileTx,"
        " #ddPathTileTargets, #ddPathTileHops, #ddPathTileLoss,"
        " #ddPathTileRtt, #ddSvcTileRunning, #ddSvcTileFailed,"
        " #ddSvcTileUnits, #ddSvcTileChanges { color: %TEXT%; }"
        "#ddLogTileEntries, #ddLogTileErrors, #ddLogTileLevels,"
        " #ddLogTilePipeline, #ddErrTileGroups, #ddErrTileCount,"
        " #ddErrTileWorst, #ddErrTileRate, #ddDepTileLibs, #ddDepTilePkg,"
        " #ddDepTileUnmapped, #ddDepTileRatio, #ddSweTilePkgs,"
        " #ddSweTileLibs, #ddSweTileResolved, #ddSweTileFams,"
        " #ddEpTileTotal, #ddEpTilePublic, #ddEpTileLocal, #ddEpTileDb,"
        " #ddSynTileChecks, #ddSynTileUp, #ddSynTileDown, #ddSynTileAvg,"
        " #ddInsTileAgents, #ddInsTileDd, #ddInsTileOtel, #ddInsTileOther,"
        " #ddTraceTileTraces, #ddTraceTileSpans, #ddTraceTileErrors,"
        " #ddTraceTileServices, #ddProfTileThreads, #ddProfTileCpu,"
        " #ddProfTileOffCpu, #ddProfTilePss, #ddDbTileCache,"
        " #ddDbTileCommits, #ddDbTileRollbacks, #ddDbTileDeadlocks,"
        " #ddSecTileExposure, #ddSecTileFindings, #ddSecTileThreats,"
        " #ddSecTileFim { color: %TEXT%; }"
        "#ddCostTileMonthly, #ddCostTileHourly, #ddCostTileCpuEff,"
        " #ddCostTileMemEff, #ddSettingsTileVersion, #ddSettingsTileRefresh,"
        " #ddSettingsTileMonitors, #ddSettingsTileSilenced { color: %TEXT%; }"
        "#ddCloudTileProvider, #ddCloudTileAge, #ddCloudTileAccrued,"
        " #ddCloudTileMonthly, #ddFleetTilePeers, #ddFleetTileCpu,"
        " #ddFleetTileMem, #ddFleetTileDown,"
        " #ddTeamTileMachines, #ddTeamTileOnline, #ddTeamTileSilent,"
        " #ddTeamTileRelay { color: %TEXT%; }"
        "#ddCloudSummary, #ddCloudDetail, #ddCloudCost, #ddCloudApp,"
        " #ddCloudFleetSummary, #ddCloudFleetNote, #ddCloudFleetDetail,"
        " #ddCloudAsgNote, #ddCloudTags,"
        " #ddCloudFootprint,"
        " #ddCloudSpendSummary, #ddCloudSpendDetail, #ddCloudSpendNote,"
        " #ddCloudTeamsNote,"
        " #ddRemoteReport"
        " { color: %MUTED%; }"
        "#ddCloudShare { color: %DIM%; }"
        "#ddDisclosure { border: none; background: transparent; }"
        "#ddDisclosureSummary { color: %MUTED%; }"
        "#ddFleetSummary, #ddFleetNote, #ddFleetDetail, #ddFleetFilterLabel"
        " { color: %MUTED%; }"
        "#ddFleetFilter { color: %TEXT%; }"
        "#ddTeamSummary, #ddTeamNote, #ddTeamDetail, #ddTeamIncidentSummary,"
        " #ddTeamIncidentDetail, #ddTeamActionStatus,"
        " #ddTeamChecksSummary, #ddTeamChecksDetail { color: %MUTED%; }"
        "#ddFleetShare { color: %DIM%; }"
        "#ddDeprecations { color: %MUTED%; }"
        "#ddHostInfoSummary { color: %DIM%; }"
        "#ddHostPlatform, #ddHostCpuInfo, #ddHostFilesystems, #ddHostNetInfo { color: %MUTED%; }"
        "#ddServices, #ddServicesSummary, #ddDeps { color: %DIM%; }"
        "#ddServicesChanges { color: %DIM%; }"
        "#ddLogs, #ddLogsSummary, #ddErrors { color: %DIM%; }"
        "#ddEndpoints, #ddInstrumentation, #ddDatabases { color: %DIM%; }"
        "#ddSynthetic, #ddSyntheticSummary { color: %DIM%; }"
        "#ddKubeSummary, #ddKubeEvents { color: %DIM%; }"
        "#ddKubeDiagnosis, #ddKubeTimeline { color: %DIM%; }"
        "#ddSettingsLabel { color: %DIM%; }"
        "#ddSettingsPath { color: %MUTED%; font-size: 9px; }"
        "#ddCopy, #ddCloudRefresh, #ddWebhookTest, #ddSilenceAdd,"
        " #ddSilenceExpire,"
        " #ddTeamAck, #ddTeamClose,"
        " #ddTeamSilence { color: %DIM%;"
        "  background-color: transparent;"
        "  border: 1px solid %BORDER%; border-radius: 2px;"
        "  padding: 2px 10px; font-size: 9px; }"
        "#ddCopy:hover, #ddCloudRefresh:hover, #ddWebhookTest:hover,"
        " #ddSilenceAdd:hover,"
        " #ddSilenceExpire:hover,"
        " #ddTeamAck:hover, #ddTeamClose:hover, #ddTeamSilence:hover {"
        "  color: %TEXT%; border-color: %MUTED%; }"
        "#ddSilenceAdd, #ddTeamAck { color: %ACCENT%; }"
        "#ddTeamAck, #ddTeamClose, #ddTeamSilence { background-color:"
        "  transparent; border: 1px solid %BORDER%; border-radius: 2px;"
        "  padding: 3px 12px; font-size: 9px; }"
        "QComboBox, QSpinBox, QDoubleSpinBox { color: %TEXT%;"
        "  background-color: %SURFACE%; border: 1px solid %BORDER%;"
        "  border-radius: 2px; padding: 2px 5px; font-size: 10px; }"
        "QComboBox::drop-down { border: 0px; width: 16px; }"
        "QComboBox::down-arrow { image: none; border-left: 4px solid"
        "  transparent; border-right: 4px solid transparent;"
        "  border-top: 5px solid %DIM%; width: 0px; height: 0px;"
        "  margin-right: 5px; }"
        "QComboBox::down-arrow:on { border-top-color: %TEXT%; }"
        "QComboBox QAbstractItemView { background-color: %SURFACE%;"
        "  color: %TEXT%; selection-background-color: %HOVER%;"
        "  selection-color: %TEXT%; outline: none;"
        "  border: 1px solid %BORDER%; }"
        "QComboBox QAbstractItemView::item { padding: 4px 8px;"
        "  min-height: 16px; }"
        "QComboBox QAbstractItemView::item:hover"
        " { background-color: %HOVER%; color: %TEXT%; }"
        "QComboBox QAbstractItemView::item:selected"
        " { background-color: %HOVER%; color: %ACCENT%; }"
        "QToolTip { background-color: #1f2229; color: %TEXT%;"
        "  border: 1px solid %BORDER%; padding: 4px 6px; }"
        // A new label always needs an explicit colour rule: without one it
        // inherits the surface and renders near-invisible (the M61c sweep).
        "#ddOpacityValue { color: %TEXT%; }"
        "#ddAccentSwatch { font-weight: bold; }"
        "#ddPresetBtn, #ddHistTierHour, #ddHistTierDay, #ddCloudTab"
        " { color: %DIM%; background-color: transparent;"
        "  border: 1px solid %BORDER%; border-radius: 2px; padding: 3px 9px; }"
        "#ddPresetBtn:hover, #ddHistTierHour:hover, #ddHistTierDay:hover,"
        " #ddCloudTab:hover { color: %TEXT%; border-color: %MUTED%; }"
        "#ddPresetBtn:checked, #ddHistTierHour:checked, #ddHistTierDay:checked,"
        " #ddCloudTab:checked { color: %ACCENT%; border-color: %ACCENT%; }"
        "#ddHistTierDay:disabled { color: %MUTED%; border-color: %BORDER%; }"
        "#ddSwatch { color: %DIM%; background-color: transparent;"
        "  border: 1px solid %BORDER%; border-radius: 2px; padding: 4px 4px 2px 4px; }"
        "#ddSwatch:hover { color: %TEXT%; border-color: %MUTED%; }"
        "#ddSwatch:checked { color: %ACCENT%; border-color: %ACCENT%; }"
        "QSlider::groove:horizontal { height: 3px; background: %BORDER%;"
        "  border-radius: 1px; }"
        "QSlider::sub-page:horizontal { background: %ACCENT%;"
        "  border-radius: 1px; }"
        "QSlider::handle:horizontal { width: 10px; height: 10px;"
        "  margin: -4px 0; border-radius: 5px; background: %TEXT%; }"
        "QCheckBox { color: %DIM%; font-size: 9px; }"
        "QCheckBox::indicator { width: 11px; height: 11px;"
        "  border: 1px solid %BORDER%; border-radius: 2px;"
        "  background-color: %SURFACE%; }"
        "QCheckBox::indicator:checked { background-color: %ACCENT%;"
        "  border-color: %ACCENT%; }"
        "#ddHistFirst, #ddHistPrev, #ddHistNext, #ddHistLast {"
        "  color: %DIM%; background-color: transparent;"
        "  border: 1px solid %BORDER%; border-radius: 2px;"
        "  padding: 3px 12px; font-size: 9px; }"
        "#ddHistFirst:hover, #ddHistPrev:hover, #ddHistNext:hover,"
        " #ddHistLast:hover { color: %TEXT%; border-color: %MUTED%; }"
        "#ddActionBtn { color: %DIM%; background-color: transparent;"
        "  border: 1px solid %BORDER%; border-radius: 2px;"
        "  padding: 3px 10px; font-size: 9px; }"
        "#ddActionBtn:hover { color: %TEXT%; border-color: %MUTED%; }"
        "#ddActionBtn:disabled { color: %MUTED%; border-color: %BORDER%; }"
        "#ddProcActionsNote, #ddContainerActionsNote, #ddServiceActionsNote"
        " { color: %MUTED%; }"
        "#ddActionStatus, #ddContainerStatus, #ddServiceStatus"
        " { color: %DIM%; }"
        "#ddHistFirst:disabled, #ddHistPrev:disabled, #ddHistNext:disabled,"
        " #ddHistLast:disabled { color: %MUTED%; }"
        "#ddHistSlider::groove:horizontal { background-color: %BORDER%;"
        "  height: 4px; border-radius: 2px; }"
        "#ddHistSlider::handle:horizontal { background-color: %ACCENT%;"
        "  width: 10px; margin: -4px 0; border-radius: 2px; }"
        "#ddHistSlider::sub-page:horizontal { background-color: %ACCENT%;"
        "  height: 4px; border-radius: 2px; }"
        "QTreeWidget { background-color: transparent; border: none;"
        "  color: %DIM%; font-size: 11px; }"
        "QTreeWidget::item { padding: 2px 0px; }"
        "QTreeWidget::item:selected { background-color: %HOVER%;"
        "  color: %TEXT%; }"
        "QTreeWidget::item:hover { background-color: %HOVER%; }"
        "QHeaderView::section { background-color: transparent; color: %MUTED%;"
        "  border: none; border-bottom: 1px solid %BORDER%; padding: 4px 8px;"
        "  font-family: monospace; font-size: 9px; font-weight: normal;"
        "  letter-spacing: 0.5px; }"
        "QScrollBar:vertical { background: transparent; width: 9px;"
        "  margin: 0; }"
        "QScrollBar::handle:vertical { background-color: %BORDER%;"
        "  border-radius: 2px; min-height: 24px; margin: 1px 2px; }"
        "QScrollBar::handle:vertical:hover { background-color: %MUTED%; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical"
        " { height: 0; }"
        "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical"
        " { background: transparent; }"
        "QScrollBar:horizontal { background: transparent; height: 9px;"
        "  margin: 0; }"
        "QScrollBar::handle:horizontal { background-color: %BORDER%;"
        "  border-radius: 2px; min-width: 24px; margin: 2px 1px; }"
        "QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal"
        " { width: 0; }"
        "QPushButton { background-color: transparent; }")
        .replace(QStringLiteral("%BG%"),
                 stylesheetColour(ui_theme::bg(), m_surfaceAlpha))
        .replace(QStringLiteral("%RAIL%"), ui_theme::rail())
        .replace(QStringLiteral("%RAISED%"), ui_theme::raised())
        .replace(QStringLiteral("%BORDER%"), ui_theme::border())
        .replace(QStringLiteral("%HOVER%"), ui_theme::hover())
        .replace(QStringLiteral("%TEXT%"), ui_theme::text())
        .replace(QStringLiteral("%DIM%"), ui_theme::dim())
        .replace(QStringLiteral("%MUTED%"), ui_theme::muted())
        .replace(QStringLiteral("%ACCENT%"), ui_theme::accent())
        .replace(QStringLiteral("%OK%"), ui_theme::ok())
        .replace(QStringLiteral("%SURFACE%"), ui_theme::surface());
}

void DashboardPanel::setAppearance(const QString &accent, int opacity,
                                   const QString &wallpaper) {
    if (ui_theme::isValidAccent(accent)) {
        m_accentHex = accent.toLower();
    }
    m_opacityPercent = qBound(40, opacity, 100);
    // An unknown id (an older config that held a file path, say) falls back to
    // the plain surface rather than an empty backdrop.
    m_wallpaper = wallpaperPresetExists(wallpaper) ? wallpaper.trimmed().toLower()
                                                   : QStringLiteral("none");
    if (m_accentSwatch != nullptr) {
        m_accentSwatch->setText(m_accentHex);
        m_accentSwatch->setStyleSheet(
            QStringLiteral("color: %1;").arg(m_accentHex));
    }
    if (m_opacitySlider != nullptr) {
        QSignalBlocker block(m_opacitySlider);
        m_opacitySlider->setValue(m_opacityPercent);
    }
    if (m_opacityValue != nullptr) {
        m_opacityValue->setText(
            QStringLiteral("%1%").arg(m_opacityPercent));
    }
    if (m_wallpaperGroup != nullptr) {
        for (QAbstractButton *button : m_wallpaperGroup->buttons()) {
            auto *tile = qobject_cast<QToolButton *>(button);
            if (tile == nullptr) {
                continue;
            }
            tile->setChecked(tile->text().compare(
                                 wallpaperPresetName(m_wallpaper),
                                 Qt::CaseInsensitive)
                             == 0);
        }
    }
}

void DashboardPanel::setBackdropAlpha(int alpha) {
    const int clamped = qBound(0, alpha, 255);
    if (clamped == m_surfaceAlpha) {
        return;
    }
    m_surfaceAlpha = clamped;
    applyTheme();
}

void DashboardPanel::applyTheme() {
    setStyleSheet(consoleStyleSheet());
    // Section banners are painted with the accent at build time, so a live
    // accent change has to re-tint them; the QSS covers the rest of the chrome.
    for (QWidget *widget : findChildren<QWidget *>()) {
        if (!widget->property("accentBanner").toBool()) {
            continue;
        }
        // The accent lives on the section dot now; the head itself carries no
        // fill, so a theme change only has to re-paint the dot.
        if (auto *dot = widget->findChild<QFrame *>(
                QStringLiteral("ddSectionDot"))) {
            dot->setStyleSheet(
                QStringLiteral("background-color: %1; border-radius: 2px;")
                    .arg(ui_theme::accent()));
        }
    }
    update();
}


void DashboardPanel::applyBoard(const QStringList &ids) {
    m_boardWidgets = ids;
    rebuildBoard();
    updateBoardValues();
    emit boardChanged(ids);
}

void DashboardPanel::rebuildBoard() {
    if (m_boardGrid == nullptr) {
        return;
    }
    m_boardValues.clear();
    m_boardSparks.clear();
    while (QLayoutItem *item = m_boardGrid->takeAt(0)) {
        if (QWidget *widget = item->widget()) {
            widget->deleteLater();
        }
        delete item;
    }
    int index = 0;
    for (const QString &id : m_boardWidgets) {
        const QString title = boardWidgetTitle(id);
        if (title.isEmpty()) {
            continue;
        }
        auto *tile = new QFrame;
        tile->setObjectName(QStringLiteral("ddTile"));
        auto *tileLayout = new QVBoxLayout(tile);
        tileLayout->setContentsMargins(12, 9, 12, 10);
        tileLayout->setSpacing(2);
        auto *head = new QHBoxLayout;
        head->setSpacing(4);
        auto *caption = new QLabel(title, tile);
        caption->setObjectName(QStringLiteral("ddCardTitle"));
        caption->setFont(panelTitleFont());
        head->addWidget(caption, 1);
        // Order is part of the choice: the first pin is what this person
        // opens the console for, so up/down move it without a drag target.
        auto move = [this](const QString &widgetId, int delta) {
            const int at = m_boardWidgets.indexOf(widgetId);
            const int to = at + delta;
            if (at < 0 || to < 0 || to >= m_boardWidgets.size()) {
                return;
            }
            QStringList next = m_boardWidgets;
            next.move(at, to);
            applyBoard(next);
        };
        if (index > 0) {
            auto *up = new QToolButton(tile);
            up->setObjectName(QStringLiteral("ddBoardUp"));
            up->setText(QString::fromUtf8("\xe2\x86\x91"));
            up->setCursor(Qt::PointingHandCursor);
            up->setFocusPolicy(Qt::NoFocus);
            up->setToolTip(QStringLiteral("move %1 earlier").arg(title));
            connect(up, &QToolButton::clicked, this,
                    [move, id]() { move(id, -1); });
            head->addWidget(up);
        }
        if (index < m_boardWidgets.size() - 1) {
            auto *down = new QToolButton(tile);
            down->setObjectName(QStringLiteral("ddBoardDown"));
            down->setText(QString::fromUtf8("\xe2\x86\x93"));
            down->setCursor(Qt::PointingHandCursor);
            down->setFocusPolicy(Qt::NoFocus);
            down->setToolTip(QStringLiteral("move %1 later").arg(title));
            connect(down, &QToolButton::clicked, this,
                    [move, id]() { move(id, 1); });
            head->addWidget(down);
        }
        auto *remove = new QToolButton(tile);
        remove->setObjectName(QStringLiteral("ddBoardRemove"));
        remove->setText(QString::fromUtf8("\xc3\x97"));
        remove->setCursor(Qt::PointingHandCursor);
        remove->setFocusPolicy(Qt::NoFocus);
        remove->setToolTip(QStringLiteral("remove %1").arg(title));
        connect(remove, &QToolButton::clicked, this, [this, id]() {
            QStringList next = m_boardWidgets;
            next.removeAll(id);
            applyBoard(next);
        });
        head->addWidget(remove);
        tileLayout->addLayout(head);
        auto *value = new QLabel(QStringLiteral("--"), tile);
        value->setObjectName(QStringLiteral("ddBoardValue"));
        value->setFont(displayFont(20, true));
        tileLayout->addWidget(value);
        auto *spark = new Sparkline(tile);
        spark->setObjectName(QStringLiteral("ddBoardSpark"));
        spark->setFixedHeight(22);
        spark->setValues(m_boardHistory.value(id));
        tileLayout->addWidget(spark);
        m_boardSparks.insert(id, spark);
        auto *note = new QLabel(tile);
        note->setObjectName(QStringLiteral("ddBoardNote"));
        note->setFont(monoFont(8));
        tileLayout->addWidget(note);
        m_boardValues.insert(id, value);
        m_boardGrid->addWidget(tile, index / 4, index % 4);
        ++index;
    }
    if (m_boardHint != nullptr) {
        m_boardHint->setVisible(m_boardWidgets.isEmpty());
        m_boardHint->setText(m_boardWidgets.isEmpty()
            ? QStringLiteral("no widgets pinned - pick one and press ADD, or "
                             "start from a preset")
            : QStringLiteral("pinned for this machine; the choice is saved "
                             "in [board] widgets"));
    }
}

namespace {
// One number per widget for the sparkline; -1 means "no reading" and is not
// charted, so a gated counter leaves a gap rather than a fake zero.
double boardSample(const QString &id, const BoardInputs &in) {
    if (id == QStringLiteral("app_cpu")) {
        return in.appCpuValid ? in.appCpuPercent : -1.0;
    }
    if (id == QStringLiteral("app_mem")) {
        return in.appRssKb > 0 ? double(in.appRssKb) / 1024.0 : -1.0;
    }
    if (id == QStringLiteral("host_cpu")) {
        return in.hostAvailable ? in.hostCpuPercent : -1.0;
    }
    if (id == QStringLiteral("host_mem")) {
        return in.hostAvailable && in.hostMemAvailableKb > 0
            ? double(in.hostMemAvailableKb) / (1024.0 * 1024.0)
            : -1.0;
    }
    if (id == QStringLiteral("host_load")) {
        return in.hostAvailable ? in.hostLoad1 : -1.0;
    }
    if (id == QStringLiteral("net_rx")) {
        return in.netRxPerSec / 1024.0;
    }
    if (id == QStringLiteral("net_tx")) {
        return in.netTxPerSec / 1024.0;
    }
    if (id == QStringLiteral("disk_util")) {
        return in.diskAvailable ? in.diskUtilPercent : -1.0;
    }
    if (id == QStringLiteral("tcp_retrans")) {
        return in.tcpAvailable ? in.tcpRetransPercent : -1.0;
    }
    if (id == QStringLiteral("containers")) {
        return in.containersRunning >= 0 ? in.containersRunning : -1.0;
    }
    if (id == QStringLiteral("kube_pods")) {
        return in.kubePods >= 0 ? in.kubePods : -1.0;
    }
    if (id == QStringLiteral("processes")) {
        return in.processes >= 0 ? in.processes : -1.0;
    }
    if (id == QStringLiteral("cloud_month")) {
        return in.cloudMonthlyUsd >= 0.0 ? in.cloudMonthlyUsd : -1.0;
    }
    return -1.0;
}
} // namespace

void DashboardPanel::updateBoardValues() {
    for (auto it = m_boardValues.cbegin(); it != m_boardValues.cend(); ++it) {
        const QString &id = it.key();
        it.value()->setText(boardWidgetValue(id, m_boardInputs));
        const double sample = boardSample(id, m_boardInputs);
        if (sample >= 0.0) {
            QList<double> &history = m_boardHistory[id];
            history.append(sample);
            while (history.size() > 60) {
                history.removeFirst();
            }
            if (auto *spark = m_boardSparks.value(id)) {
                spark->setValues(history);
            }
        }
    }
}

QWidget *DashboardPanel::buildOverviewView() {
    auto *view = new QWidget(this);
    auto *content = new QWidget(view);
    content->setObjectName(QStringLiteral("ddScrollContent"));
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 12, 12, 8);
    layout->setSpacing(8);

    // --- KPI tile row (img3/img4 style): caption, huge value, delta.
    m_cpuValue = new QLabel(QStringLiteral("--"), view);
    m_cpuValue->setObjectName(QStringLiteral("ddCpu"));
    m_memValue = new QLabel(QStringLiteral("--"), view);
    m_memValue->setObjectName(QStringLiteral("ddMem"));
    m_procCount = new QLabel(QStringLiteral("0"), view);
    m_procCount->setObjectName(QStringLiteral("ddProcCount"));
    m_statusBig = new QLabel(QStringLiteral("IDLE"), view);
    m_statusBig->setObjectName(QStringLiteral("ddStatusBig"));

    auto *tiles = new QHBoxLayout();
    tiles->setSpacing(10);
    auto *cpuTile = makeTile(QStringLiteral("CPU"), m_cpuValue,
                             &m_deltaCpu, view);
    auto *memTile = makeTile(QStringLiteral("MEMORY (RSS)"), m_memValue,
                             &m_deltaMem, view);
    auto *procTile = makeTile(QStringLiteral("PROCESSES"), m_procCount,
                              &m_deltaProc, view);
    auto *statusTile = makeTile(QStringLiteral("STATUS"), m_statusBig,
                                nullptr, view);
    tiles->addWidget(cpuTile, 1);
    tiles->addWidget(memTile, 1);
    tiles->addWidget(procTile, 1);
    tiles->addWidget(statusTile, 1);
    layout->addLayout(tiles);

    // --- MY BOARD: the pins somebody chose, in the order they chose them.
    // Datadog's dashboards are a grid of widgets over a query API; this is the
    // honest local equivalent - a fixed catalog of measured values, pinned and
    // persisted, never a query language.
    auto *boardCard = new QFrame(view);
    boardCard->setObjectName(QStringLiteral("ddCard"));
    auto *boardLayout = new QVBoxLayout(boardCard);
    boardLayout->setContentsMargins(14, 10, 14, 12);
    boardLayout->setSpacing(8);
    auto *boardHead = new QHBoxLayout;
    boardHead->setSpacing(8);
    boardHead->addWidget(makeTitle(QStringLiteral("MY BOARD"), boardCard));
    boardHead->addStretch(1);
    for (const QString &preset : {QStringLiteral("host"),
                                   QStringLiteral("containers"),
                                   QStringLiteral("web")}) {
        auto *button = new QPushButton(preset.toUpper(), boardCard);
        button->setObjectName(QStringLiteral("ddBoardPreset"));
        button->setCursor(Qt::PointingHandCursor);
        button->setFocusPolicy(Qt::NoFocus);
        connect(button, &QPushButton::clicked, this, [this, preset]() {
            applyBoard(boardPreset(preset));
        });
        boardHead->addWidget(button);
    }
    m_boardAdd = new QComboBox(boardCard);
    m_boardAdd->setObjectName(QStringLiteral("ddBoardAdd"));
    for (const BoardWidgetInfo &widget : boardCatalog()) {
        m_boardAdd->addItem(widget.title, widget.id);
    }
    auto *add = new QPushButton(QStringLiteral("ADD"), boardCard);
    add->setObjectName(QStringLiteral("ddBoardAddButton"));
    add->setCursor(Qt::PointingHandCursor);
    add->setFocusPolicy(Qt::NoFocus);
    connect(add, &QPushButton::clicked, this, [this]() {
        if (m_boardAdd == nullptr) {
            return;
        }
        const QString id = m_boardAdd->currentData().toString();
        if (id.isEmpty() || m_boardWidgets.contains(id)
            || m_boardWidgets.size() >= 12) {
            return;
        }
        QStringList next = m_boardWidgets;
        next.append(id);
        applyBoard(next);
    });
    boardHead->addWidget(m_boardAdd);
    boardHead->addWidget(add);
    boardLayout->addLayout(boardHead);
    m_boardHint = new QLabel(boardCard);
    m_boardHint->setObjectName(QStringLiteral("ddBoardHint"));
    m_boardHint->setFont(monoFont(9));
    m_boardHint->setWordWrap(true);
    m_boardHint->setMinimumWidth(1);
    boardLayout->addWidget(m_boardHint);
    auto *boardHost = new QWidget(boardCard);
    m_boardGrid = new QGridLayout(boardHost);
    m_boardGrid->setContentsMargins(0, 0, 0, 0);
    m_boardGrid->setSpacing(8);
    boardLayout->addWidget(boardHost);
    layout->addWidget(boardCard);
    rebuildBoard();


    // --- Chart panels in the DD three-across grid (img1/img2).
    m_chartCpu = new TimeseriesChart(view);
    m_chartCpu->setUnit(QStringLiteral("Percent"));
    m_chartCpu->setSeriesName(QStringLiteral("crowsnest.cpu.percent"));
    m_chartMem = new TimeseriesChart(view);
    m_chartMem->setUnit(QStringLiteral("Megabytes"));
    m_chartMem->setSeriesName(QStringLiteral("crowsnest.mem.rss"));
    m_chartProc = new TimeseriesChart(view);
    m_chartProc->setUnit(QStringLiteral("Processes"));
    m_chartProc->setSeriesName(QStringLiteral("crowsnest.process.count"));
    m_chartProc->setIntegerAxis(true);
    m_chartProc->setBarMode(true);

    layout->addWidget(makeBanner(QStringLiteral("FOCUSED APP"),
        ui_theme::accent(), view));
    auto *focusRow = new QHBoxLayout();
    focusRow->setSpacing(10);
    focusRow->addWidget(
        makeChartCard(QStringLiteral("CPU (%)"), m_chartCpu, view), 1);
    focusRow->addWidget(
        makeChartCard(QStringLiteral("Memory (RSS, MB)"), m_chartMem, view), 1);
    focusRow->addWidget(
        makeChartCard(QStringLiteral("Process count"), m_chartProc, view), 1);
    layout->addLayout(focusRow);

    m_chartHostCpu = new TimeseriesChart(view);
    m_chartHostCpu->setUnit(QStringLiteral("Percent"));
    m_chartHostCpu->setSeriesName(QStringLiteral("system.cpu.idle(*)"));
    m_chartHostMem = new TimeseriesChart(view);
    m_chartHostMem->setUnit(QStringLiteral("Gigabytes"));
    m_chartHostMem->setSeriesName(QStringLiteral("system.mem.available"));
    m_chartLoad = new TimeseriesChart(view);
    m_chartLoad->setUnit(QStringLiteral("Load"));
    m_chartLoad->setSeriesName(QStringLiteral("system.load.1"));
    m_chartLoad->setBarMode(true);

    layout->addWidget(makeBanner(QStringLiteral("HOST"),
        ui_theme::banner(), view));
    auto *hostRow = new QHBoxLayout();
    hostRow->setSpacing(10);
    hostRow->addWidget(
        makeChartCard(QStringLiteral("Host CPU (%)"), m_chartHostCpu, view),
        1);
    hostRow->addWidget(
        makeChartCard(QStringLiteral("Memory available (GB)"),
                      m_chartHostMem, view),
        1);
    hostRow->addWidget(
        makeChartCard(QStringLiteral("Load (1m)"), m_chartLoad, view), 1);
    layout->addLayout(hostRow);

    m_chartNet = new TimeseriesChart(view);
    m_chartNet->setUnit(QStringLiteral("Kilobytes/second"));
    m_chartNet->setSeriesName(QStringLiteral("system.net.rx"));
    m_chartNet->setSeriesNameB(QStringLiteral("system.net.tx"));
    m_chartDisk = new TimeseriesChart(view);
    m_chartDisk->setUnit(QStringLiteral("Kilobytes/second"));
    m_chartDisk->setSeriesName(QStringLiteral("system.disk.read"));
    m_chartDisk->setSeriesNameB(QStringLiteral("system.disk.write"));
    m_chartDiskUtil = new TimeseriesChart(view);
    m_chartDiskUtil->setUnit(QStringLiteral("Percent"));
    m_chartDiskUtil->setSeriesName(QStringLiteral("system.disk.util"));

    // I/O is the third question on this page, not the first: the focused app
    // and the host answer "is it the app or the machine". The band folds so
    // the page opens on the two answers, and its summary still states what is
    // inside.
    auto *ioBody = new QWidget(view);
    auto *ioRow = new QHBoxLayout(ioBody);
    ioRow->setContentsMargins(0, 0, 0, 0);
    ioRow->setSpacing(10);
    ioRow->addWidget(
        makeChartCard(QStringLiteral("Network (kB/s)"), m_chartNet, ioBody), 1);
    ioRow->addWidget(
        makeChartCard(QStringLiteral("Disk read/write (kB/s)"), m_chartDisk,
                      ioBody),
        1);
    ioRow->addWidget(
        makeChartCard(QStringLiteral("Disk utilization (%)"),
                      m_chartDiskUtil, ioBody),
        1);
    layout->addWidget(makeCollapsibleCard(
        QStringLiteral("I/O & NETWORK"), ioBody,
        QStringLiteral("network, disk read/write and device utilisation - "
                       "open to expand"),
        view));

    // --- Text insight cards carried over (Datadog text panels).
    m_hostCpu = new QLabel(QStringLiteral("--"), view);
    m_hostCpu->setObjectName(QStringLiteral("ddHostCpu"));
    m_hostCpu->setFont(monoFont(14, true));
    m_hostMem = new QLabel(QStringLiteral("--"), view);
    m_hostMem->setObjectName(QStringLiteral("ddHostMem"));
    m_hostMem->setFont(monoFont(14, true));
    m_hostDisk = new QLabel(QStringLiteral("--"), view);
    m_hostDisk->setObjectName(QStringLiteral("ddHostDisk"));
    m_hostDisk->setFont(monoFont(14, true));
    m_hostNet = new QLabel(QStringLiteral("--"), view);
    m_hostNet->setObjectName(QStringLiteral("ddHostNet"));
    m_hostNet->setFont(monoFont(14, true));
    m_hostLoad = new QLabel(QStringLiteral("--"), view);
    m_hostLoad->setObjectName(QStringLiteral("ddHostLoad"));
    m_hostLoad->setFont(monoFont(14, true));

    m_hostCpuSpark = new Sparkline(view);
    m_hostCpuSpark->setObjectName(QStringLiteral("ddHostCpuSpark"));
    auto *hostCpuContent = new QWidget(view);
    auto *hostCpuLayout = new QVBoxLayout(hostCpuContent);
    hostCpuLayout->setContentsMargins(0, 0, 0, 0);
    hostCpuLayout->setSpacing(4);
    hostCpuLayout->addWidget(m_hostCpu);
    hostCpuLayout->addWidget(m_hostCpuSpark);

    // Compact KPI line row (values the tests pin by objectName).
    auto *kpiRow = new QHBoxLayout();
    kpiRow->setSpacing(10);
    kpiRow->addWidget(makeStatCard(QStringLiteral("HOST CPU"),
                                   hostCpuContent, view), 1);
    kpiRow->addWidget(makeStatCard(QStringLiteral("MEM AVAILABLE"),
                                   m_hostMem, view), 1);
    kpiRow->addWidget(makeStatCard(QStringLiteral("DISK FREE"), m_hostDisk,
                                   view),
                      1);
    kpiRow->addWidget(makeStatCard(QStringLiteral("NET rx / tx"), m_hostNet,
                                   view),
                      1);
    kpiRow->addWidget(makeStatCard(QStringLiteral("LOAD 1m"), m_hostLoad,
                                   view),
                      1);
    layout->addLayout(kpiRow);

    // Watchdog analytic section: two-across grid + insights card.
    m_watchdog = new QLabel(QStringLiteral("--"), view);
    m_watchdog->setObjectName(QStringLiteral("ddWatchdog"));
    m_watchdog->setFont(monoFont(10));
    m_watchdog->setWordWrap(false);
    m_runtime = new QLabel(QStringLiteral("--"), view);
    m_runtime->setObjectName(QStringLiteral("ddRuntime"));
    m_runtime->setFont(monoFont(10));
    m_runtime->setWordWrap(false);
    m_forecast = new QLabel(QStringLiteral("--"), view);
    m_forecast->setObjectName(QStringLiteral("ddForecast"));
    m_forecast->setFont(monoFont(10));
    m_forecast->setWordWrap(false);
    m_insights = new QLabel(QStringLiteral("--"), view);
    m_insights->setObjectName(QStringLiteral("ddInsights"));
    m_insights->setFont(monoFont(10));
    m_insights->setWordWrap(false);

    auto *insightGrid = new QGridLayout();
    insightGrid->setSpacing(10);
    insightGrid->addWidget(
        makeCard(QStringLiteral("WATCHDOG (anomaly detection)"), m_watchdog,
                 view),
        0, 0);
    insightGrid->addWidget(
        makeCard(QStringLiteral("RUNTIME (SSI)"), m_runtime, view), 0, 1);
    insightGrid->addWidget(
        makeCard(QStringLiteral("FORECAST (predictive)"), m_forecast, view),
        1, 0);
    insightGrid->addWidget(
        makeCard(QStringLiteral("WATCHDOG INSIGHTS"), m_insights, view), 1, 1);
    layout->addLayout(insightGrid, 2);

    // Fit the viewport width: width-minimum clamps let long mono lines
    // clip instead of widening the page (heights stay natural).
    for (QLabel *label : {m_hostCpu, m_hostMem, m_hostDisk, m_hostNet,
                          m_hostLoad, m_watchdog, m_runtime, m_forecast,
                          m_insights}) {
        label->setMinimumWidth(1);
    }

    layout->addStretch(1);

    auto *scroll = new QScrollArea(view);
    scroll->setObjectName(QStringLiteral("ddScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setWidget(content);
    content->setAttribute(Qt::WA_StyledBackground, true);
    content->setObjectName(QStringLiteral("ddScrollContent"));
    auto *outer = new QVBoxLayout(view);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(scroll);
    return view;
}

void DashboardPanel::updateOverviewText(const DisplaySnapshot &snapshot) {
    setDeltaLabel(m_deltaCpu, m_cpuStore, m_cadenceMs, true);
    setDeltaLabel(m_deltaMem, m_memStore, m_cadenceMs, false);
    setDeltaLabel(m_deltaProc, m_procStore, m_cadenceMs, false);

    if (m_cpuValue != nullptr && snapshot.cpuValid) {
        const QString c =
            snapshot.cpuPercent >= 90.0
                ? ui_theme::crit()
                : (snapshot.cpuPercent >= 78.0 ? ui_theme::warn()
                                               : ui_theme::text());
        m_cpuValue->setStyleSheet(
            QStringLiteral("color: %1;").arg(c));
    }
    if (m_statusBig != nullptr) {
        m_statusBig->setStyleSheet(
            QStringLiteral("color: %1;").arg(statusColor(snapshot.status)));
    }

    if (m_timeChip != nullptr && m_cadenceMs > 0.0) {
        const int samples = static_cast<int>(m_procStore.size());
        const int minutes = std::max(1, static_cast<int>(std::lround(
            samples * m_cadenceMs / 60000.0)));
        m_timeChip->setText(minutes >= 55
            ? QStringLiteral("Past 1 Hour")
            : QStringLiteral("Past %1 Min").arg(minutes));
    }

    if (m_footer != nullptr) {
        const QString green = QStringLiteral("<span style=\"color:%1\">●</span>")
            .arg(ui_theme::ok());
        const QString amber = QStringLiteral("<span style=\"color:%1\">●</span>")
            .arg(ui_theme::warn());
        const QString tail = snapshot.hostAvailable
            ? QStringLiteral("%1 All Systems Operational").arg(green)
            : (snapshot.hostWarming
                ? QStringLiteral("%1 Collector warming up").arg(amber)
                : QStringLiteral("%1 Host data unavailable").arg(amber));
        m_footer->setText(QStringLiteral(
                              "crowsnest %1 · local collection only · "
                              "no telemetry · %2")
                              .arg(QCoreApplication::applicationVersion())
                              .arg(tail));
    }
}

QWidget *DashboardPanel::buildMetricsView() {
    auto *view = new QWidget(this);
    auto *content = new QWidget(view);
    content->setObjectName(QStringLiteral("ddScrollContent"));
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 12, 12, 8);
    layout->setSpacing(8);

    // --- KPI tile row (img3 style, receiver telemetry vocabulary).
    m_statMetrics = new QLabel(QStringLiteral("0"), view);
    m_statMetrics->setObjectName(QStringLiteral("ddStatMetrics"));
    m_statEvents = new QLabel(QStringLiteral("0"), view);
    m_statEvents->setObjectName(QStringLiteral("ddStatEvents"));
    m_statSvc = new QLabel(QStringLiteral("0"), view);
    m_statSvc->setObjectName(QStringLiteral("ddStatSvc"));
    m_statErrors = new QLabel(QStringLiteral("0"), view);
    m_statErrors->setObjectName(QStringLiteral("ddStatErrors"));

    auto *tiles = new QHBoxLayout();
    tiles->setSpacing(10);
    tiles->addWidget(makeTile(QStringLiteral("METRICS RECEIVED"),
                              m_statMetrics, &m_deltaMetrics, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("EVENTS"), m_statEvents,
                              &m_deltaEvents, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("SERVICE CHECKS"), m_statSvc,
                              &m_deltaSvc, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("PARSE ERRORS"), m_statErrors,
                              &m_deltaErr, view), 1);
    layout->addLayout(tiles);

    // --- RECEIVER line (kept label; DD status-section vocabulary).
    m_statsdSummary = new QLabel(QStringLiteral("--"), view);
    m_statsdSummary->setObjectName(QStringLiteral("ddStatsdSummary"));
    m_statsdSummary->setFont(monoFont(13, true));
    layout->addWidget(makeBanner(QStringLiteral("DOGSTATSD RECEIVER"),
        ui_theme::accent(), view));
    layout->addWidget(makeCard(
        QStringLiteral("receiver (127.0.0.1:8125)"), m_statsdSummary, view));

    // --- Telemetry chart rows (per-tick ingest rates, img2 panels).
    m_chartStatRate = new TimeseriesChart(view);
    m_chartStatRate->setUnit(QStringLiteral("Metrics/second"));
    m_chartStatRate->setSeriesName(QStringLiteral("dogstatsd.metrics"));
    m_chartStatRate->setBarMode(true);
    m_chartStatEvents = new TimeseriesChart(view);
    m_chartStatEvents->setUnit(QStringLiteral("Events/second"));
    m_chartStatEvents->setSeriesName(
        QStringLiteral("dogstatsd.events_received"));
    m_chartStatEvents->setSeriesNameB(
        QStringLiteral("dogstatsd.checks_received"));
    m_chartStatErrors = new TimeseriesChart(view);
    m_chartStatErrors->setUnit(QStringLiteral("Errors"));
    m_chartStatErrors->setSeriesName(
        QStringLiteral("dogstatsd.parse_errors"));
    m_chartStatErrors->setSeriesColors(QColor(ui_theme::crit()),
                                       QColor(ui_theme::seriesB()));

    layout->addWidget(makeBanner(QStringLiteral("TELEMETRY"),
        ui_theme::banner(), view));
    auto *teleRow = new QHBoxLayout();
    teleRow->setSpacing(10);
    teleRow->addWidget(makeChartCard(QStringLiteral("Metrics ingested"),
                                     m_chartStatRate, view), 1);
    teleRow->addWidget(makeChartCard(QStringLiteral("Events & service checks"),
                                     m_chartStatEvents, view), 1);
    teleRow->addWidget(makeChartCard(QStringLiteral("Parse errors"),
                                     m_chartStatErrors, view), 1);
    layout->addLayout(teleRow);

    // --- Series table (Metrics-Explorer style, img2 naming).
    m_statsdSeriesTree = new QTreeWidget(view);
    m_statsdSeriesTree->setObjectName(QStringLiteral("ddStatTree"));
    m_statsdSeriesTree->setColumnCount(5);
    m_statsdSeriesTree->setHeaderLabels({QStringLiteral("Metric"),
                                         QStringLiteral("Type"),
                                         QStringLiteral("Tags"),
                                         QStringLiteral("Value"),
                                         QStringLiteral("Count")});
    m_statsdSeriesTree->setRootIsDecorated(false);
    m_statsdSeriesTree->setSelectionMode(QAbstractItemView::NoSelection);
    m_statsdSeriesTree->setFocusPolicy(Qt::NoFocus);
    m_statsdSeriesTree->header()->setSectionResizeMode(
        0, QHeaderView::Stretch);
    m_statsdSeriesTree->header()->setSectionResizeMode(
        2, QHeaderView::Stretch);
    for (int i : {1, 3, 4}) {
        m_statsdSeriesTree->header()->setSectionResizeMode(
            i, QHeaderView::ResizeToContents);
    }

    m_statsd = new QLabel(QStringLiteral("--"), view);
    m_statsd->setObjectName(QStringLiteral("ddStatsd"));
    m_statsd->setFont(monoFont(10));
    m_statsd->setWordWrap(false);

    layout->addWidget(makeBanner(QStringLiteral("SERIES"),
        ui_theme::warn(), view));
    layout->addWidget(makeCard(QStringLiteral("SERIES EXPLORER"),
                               m_statsdSeriesTree, view), 2);
    layout->addWidget(makeCard(QStringLiteral("DETAIL"), m_statsd, view), 1);

    // Fit the viewport width: width-only clamps (heights stay natural;
    // min 1x1 collapses labels to zero height, M61 triage).
    m_statsdSummary->setMinimumWidth(1);
    m_statsd->setMinimumWidth(1);

    auto *scroll = new QScrollArea(view);
    scroll->setObjectName(QStringLiteral("ddScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setWidget(content);
    content->setAttribute(Qt::WA_StyledBackground, true);
    auto *outer = new QVBoxLayout(view);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(scroll);
    return view;
}

QWidget *DashboardPanel::buildSloView() {
    auto *view = new QWidget(this);
    auto *content = new QWidget(view);
    content->setObjectName(QStringLiteral("ddScrollContent"));
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 12, 12, 8);
    layout->setSpacing(8);

    // --- Attainment tile row (Nobl9 model: objective/SLI/budget/burn).
    m_sloSli = new QLabel(QStringLiteral("--"), view);
    m_sloSli->setObjectName(QStringLiteral("ddSloSli"));
    m_sloObj = new QLabel(QStringLiteral("--"), view);
    m_sloObj->setObjectName(QStringLiteral("ddSloObj"));
    m_sloBudget = new QLabel(QStringLiteral("--"), view);
    m_sloBudget->setObjectName(QStringLiteral("ddSloBudget"));
    m_sloBurn = new QLabel(QStringLiteral("--"), view);
    m_sloBurn->setObjectName(QStringLiteral("ddSloBurn"));

    auto *tiles = new QHBoxLayout();
    tiles->setSpacing(10);
    tiles->addWidget(makeTile(QStringLiteral("SLI"), m_sloSli,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("OBJECTIVE"), m_sloObj,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("BUDGET LEFT"),
                              m_sloBudget, nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("BURN RATE"), m_sloBurn,
                              nullptr, view), 1);
    layout->addLayout(tiles);

    // --- Attainment card (name + met/exhausted chip + counts).
    m_sloSummary = new QLabel(QStringLiteral("--"), view);
    m_sloSummary->setObjectName(QStringLiteral("ddSloSummary"));
    m_sloSummary->setFont(monoFont(11));
    m_sloSummary->setTextFormat(Qt::RichText);
    m_sloSummary->setWordWrap(false);

    layout->addWidget(makeBanner(QStringLiteral("SLO ATTAINMENT"),
        ui_theme::accent(), view));
    layout->addWidget(makeCard(QStringLiteral("AVAILABILITY"),
                               m_sloSummary, view), 1);

    // --- SLI/budget history (Crowsnest-own rolling counters).
    m_chartSlo = new TimeseriesChart(view);
    m_chartSlo->setUnit(QStringLiteral("Percent"));
    m_chartSlo->setSeriesName(QStringLiteral("crowsnest.slo.sli"));
    m_chartSlo->setSeriesNameB(QStringLiteral("crowsnest.slo.budget"));

    layout->addWidget(makeBanner(QStringLiteral("SLI / ERROR BUDGET"),
        ui_theme::banner(), view));
    layout->addWidget(makeChartCard(QStringLiteral("SLI & budget remaining"),
                                    m_chartSlo, view));

    // --- Per-window burn rates (colored by exhaustion speed).
    m_slo = new QLabel(QStringLiteral("--"), view);
    m_slo->setObjectName(QStringLiteral("ddSlo"));
    m_slo->setFont(monoFont(10));
    m_slo->setTextFormat(Qt::RichText);
    m_slo->setWordWrap(false);

    layout->addWidget(makeBanner(QStringLiteral("BURN WINDOWS"),
        ui_theme::warn(), view));
    layout->addWidget(makeCard(QStringLiteral("BURN RATE BY WINDOW"),
                               m_slo, view), 2);

    // Fit the viewport width: width-only clamps (heights stay natural).
    m_sloSummary->setMinimumWidth(1);
    m_slo->setMinimumWidth(1);

    auto *scroll = new QScrollArea(view);
    scroll->setObjectName(QStringLiteral("ddScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setWidget(content);
    content->setAttribute(Qt::WA_StyledBackground, true);
    auto *outer = new QVBoxLayout(view);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(scroll);
    return view;
}

QWidget *DashboardPanel::buildAlertsView() {
    auto *view = new QWidget(this);
    auto *content = new QWidget(view);
    content->setObjectName(QStringLiteral("ddScrollContent"));
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 12, 12, 8);
    layout->setSpacing(8);

    // --- Monitor-status tile row (status:critical / status:warning
    // vocabulary from the Datadog agent monitor telemetry).
    m_alOpen = new QLabel(QStringLiteral("0"), view);
    m_alOpen->setObjectName(QStringLiteral("ddAlOpen"));
    m_alCrit = new QLabel(QStringLiteral("0"), view);
    m_alCrit->setObjectName(QStringLiteral("ddAlCrit"));
    m_alWarn = new QLabel(QStringLiteral("0"), view);
    m_alWarn->setObjectName(QStringLiteral("ddAlWarn"));
    m_alResolved = new QLabel(QStringLiteral("0"), view);
    m_alResolved->setObjectName(QStringLiteral("ddAlResolved"));

    auto *tiles = new QHBoxLayout();
    tiles->setSpacing(10);
    tiles->addWidget(makeTile(QStringLiteral("OPEN ALERTS"),
                              m_alOpen, nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("CRITICAL"),
                              m_alCrit, nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("WARNINGS"),
                              m_alWarn, nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("RESOLVED"),
                              m_alResolved, nullptr, view), 1);
    layout->addLayout(tiles);

    // --- Active monitor list (severity chips stay rich-text colored;
    // the M60 #ddAlerts QSS rule removal keeps spans colorized).
    m_alerts = new QLabel(QStringLiteral("no active alerts"), view);
    m_alerts->setObjectName(QStringLiteral("ddAlerts"));
    m_alerts->setFont(monoFont(11));
    m_alerts->setWordWrap(false);
    // A monitor's runbook is a link on its row; clicking opens it.
    m_alerts->setOpenExternalLinks(true);

    layout->addWidget(makeBanner(QStringLiteral("ACTIVE ALERTS"),
        ui_theme::accent(), view));
    layout->addWidget(makeCard(QStringLiteral("MONITOR STATUS"),
                               m_alerts, view), 2);

    // --- Transition telemetry (ours; counter names in the agent family
    // monitor_id / datadogmonitors / notifications_sent).
    m_chartAlertTrans = new TimeseriesChart(view);
    m_chartAlertTrans->setUnit(QStringLiteral("Transitions"));
    m_chartAlertTrans->setSeriesName(QStringLiteral("crowsnest.alerts.fired"));
    m_chartAlertTrans->setSeriesNameB(QStringLiteral("crowsnest.alerts.resolved"));
    m_chartAlertTrans->setIntegerAxis(true);
    m_chartAlertTrans->setBarMode(true);

    layout->addWidget(makeBanner(QStringLiteral("TRANSITIONS"),
        ui_theme::banner(), view));
    layout->addWidget(makeChartCard(QStringLiteral("Alerts fired & resolved"),
                                    m_chartAlertTrans, view));

    // --- Panel-side event timeline (fired/resolved marks with timestamps).
    m_alertTimeline = new QLabel(QStringLiteral("--"), view);
    m_alertTimeline->setObjectName(QStringLiteral("ddAlertTimeline"));
    m_alertTimeline->setFont(monoFont(10));
    m_alertTimeline->setTextFormat(Qt::RichText);
    m_alertTimeline->setWordWrap(false);

    layout->addWidget(makeBanner(QStringLiteral("TIMELINE"),
        ui_theme::warn(), view));
    layout->addWidget(makeCard(QStringLiteral("EVENT HISTORY"),
                               m_alertTimeline, view), 1);

    // --- Silences (M75, Alertmanager model): mute one monitor for a while
    // without disabling it. The rule keeps evaluating and the ACTIVE ALERTS
    // card keeps showing the breach, but no webhook or incident is raised
    // while the window is live.
    m_silenceTarget = new QComboBox(view);
    m_silenceTarget->setObjectName(QStringLiteral("ddSilenceTarget"));
    m_silenceTarget->setMinimumWidth(1);
    m_silenceMinutes = new QSpinBox(view);
    m_silenceMinutes->setObjectName(QStringLiteral("ddSilenceMinutes"));
    m_silenceMinutes->setRange(1, 24 * 60);
    m_silenceMinutes->setValue(30);
    m_silenceMinutes->setSuffix(QStringLiteral(" min"));
    m_silenceAdd = new QPushButton(QStringLiteral("SNOOZE"), view);
    m_silenceAdd->setObjectName(QStringLiteral("ddSilenceAdd"));
    m_silenceAdd->setCursor(Qt::PointingHandCursor);
    m_silenceExpire = new QPushButton(QStringLiteral("EXPIRE"), view);
    m_silenceExpire->setObjectName(QStringLiteral("ddSilenceExpire"));
    m_silenceExpire->setCursor(Qt::PointingHandCursor);
    connect(m_silenceAdd, &QPushButton::clicked, this,
            &DashboardPanel::requestSilence);
    connect(m_silenceExpire, &QPushButton::clicked, this,
            &DashboardPanel::expireSelectedSilence);

    m_silenceSummary = new QLabel(QStringLiteral("--"), view);
    m_silenceSummary->setObjectName(QStringLiteral("ddSilenceSummary"));
    m_silenceSummary->setFont(monoFont(10));
    m_silenceSummary->setMinimumWidth(1);
    m_silenceSummary->setWordWrap(false);
    m_silenceList = new QLabel(QStringLiteral("--"), view);
    m_silenceList->setObjectName(QStringLiteral("ddSilenceList"));
    m_silenceList->setFont(monoFont(10));
    m_silenceList->setMinimumWidth(1);
    m_silenceList->setWordWrap(false);

    auto *silenceBox = new QWidget(view);
    auto *silenceLayout = new QVBoxLayout(silenceBox);
    silenceLayout->setContentsMargins(0, 0, 0, 0);
    silenceLayout->setSpacing(5);
    auto *silenceRow = new QHBoxLayout();
    silenceRow->setSpacing(6);
    silenceRow->addWidget(m_silenceTarget, 2);
    silenceRow->addWidget(m_silenceMinutes, 1);
    silenceRow->addWidget(m_silenceAdd);
    silenceRow->addWidget(m_silenceExpire);
    silenceLayout->addLayout(silenceRow);
    silenceLayout->addWidget(m_silenceSummary);
    silenceLayout->addWidget(m_silenceList);

    layout->addWidget(makeBanner(QStringLiteral("SILENCES"),
        ui_theme::accent(), view));
    layout->addWidget(makeCard(QStringLiteral("QUIET WINDOWS"),
                               silenceBox, view), 1);

    // Fit the viewport width: width-only clamps (heights stay natural).
    m_alerts->setMinimumWidth(1);
    m_alertTimeline->setMinimumWidth(1);

    auto *scroll = new QScrollArea(view);
    scroll->setObjectName(QStringLiteral("ddScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setWidget(content);
    content->setAttribute(Qt::WA_StyledBackground, true);
    auto *outer = new QVBoxLayout(view);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(scroll);
    return view;
}

QWidget *DashboardPanel::buildIncidentsView() {
    auto *view = new QWidget(this);
    auto *content = new QWidget(view);
    content->setObjectName(QStringLiteral("ddScrollContent"));
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 12, 12, 8);
    layout->setSpacing(8);

    // --- Incident-status tile row (Alertmanager-style grouping, M35;
    // severity vocabulary per the agent strings).
    m_incOpen = new QLabel(QStringLiteral("0"), view);
    m_incOpen->setObjectName(QStringLiteral("ddIncOpen"));
    m_incCrit = new QLabel(QStringLiteral("0"), view);
    m_incCrit->setObjectName(QStringLiteral("ddIncCrit"));
    m_incWarn = new QLabel(QStringLiteral("0"), view);
    m_incWarn->setObjectName(QStringLiteral("ddIncWarn"));
    m_incResolved = new QLabel(QStringLiteral("0"), view);
    m_incResolved->setObjectName(QStringLiteral("ddIncResolved"));

    auto *tiles = new QHBoxLayout();
    tiles->setSpacing(10);
    tiles->addWidget(makeTile(QStringLiteral("OPEN INCIDENTS"),
                              m_incOpen, nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("CRITICAL"),
                              m_incCrit, nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("WARNINGS"),
                              m_incWarn, nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("RESOLVED"),
                              m_incResolved, nullptr, view), 1);
    layout->addLayout(tiles);

    // --- Active incident list (grouped Alertmanager-style rows).
    m_incidentsSummary = new QLabel(QStringLiteral("--"), view);
    m_incidentsSummary->setObjectName(QStringLiteral("ddIncidentsSummary"));
    m_incidentsSummary->setFont(monoFont(11));
    m_incidentsSummary->setTextFormat(Qt::RichText);
    m_incidentsSummary->setWordWrap(false);

    layout->addWidget(makeBanner(QStringLiteral("OPEN INCIDENTS"),
        ui_theme::accent(), view));
    layout->addWidget(makeCard(QStringLiteral("GROUPED BY ALERT"),
                               m_incidentsSummary, view), 2);

    // --- Open-incident count per tick (Crowsnest-own history counter).
    m_chartIncOpen = new TimeseriesChart(view);
    m_chartIncOpen->setUnit(QStringLiteral("Incidents"));
    m_chartIncOpen->setSeriesName(QStringLiteral("crowsnest.incidents.open"));
    m_chartIncOpen->setIntegerAxis(true);

    layout->addWidget(makeBanner(QStringLiteral("OPEN OVER TIME"),
        ui_theme::banner(), view));
    layout->addWidget(makeChartCard(QStringLiteral("Open incidents"),
                                    m_chartIncOpen, view));

    m_incidents = new QLabel(QStringLiteral("no incidents"), view);
    m_incidents->setObjectName(QStringLiteral("ddIncidents"));
    m_incidents->setFont(monoFont(10));
    m_incidents->setWordWrap(false);

    layout->addWidget(makeBanner(QStringLiteral("HISTORY"),
        ui_theme::warn(), view));
    layout->addWidget(makeCard(QStringLiteral("TRACKER SNAPSHOTS"),
                               m_incidents, view), 1);

    // Fit the viewport width: width-only clamps (heights stay natural).
    m_incidentsSummary->setMinimumWidth(1);
    m_incidents->setMinimumWidth(1);

    auto *scroll = new QScrollArea(view);
    scroll->setObjectName(QStringLiteral("ddScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setWidget(content);
    content->setAttribute(Qt::WA_StyledBackground, true);
    auto *outer = new QVBoxLayout(view);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(scroll);
    return view;
}

QWidget *DashboardPanel::buildProfilesView() {
    auto *view = new QWidget(this);
    auto *content = new QWidget(view);
    content->setObjectName(QStringLiteral("ddScrollContent"));
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 12, 12, 8);
    layout->setSpacing(8);

    // --- Thread-profile tiles (M37: thread-level cpu/off-cpu/pss).
    m_profTileThreads = new QLabel(QStringLiteral("--"), view);
    m_profTileThreads->setObjectName(QStringLiteral("ddProfTileThreads"));
    m_profTileCpu = new QLabel(QStringLiteral("--"), view);
    m_profTileCpu->setObjectName(QStringLiteral("ddProfTileCpu"));
    m_profTileOffCpu = new QLabel(QStringLiteral("--"), view);
    m_profTileOffCpu->setObjectName(QStringLiteral("ddProfTileOffCpu"));
    m_profTilePss = new QLabel(QStringLiteral("--"), view);
    m_profTilePss->setObjectName(QStringLiteral("ddProfTilePss"));

    auto *tiles = new QHBoxLayout();
    tiles->setSpacing(10);
    tiles->addWidget(makeTile(QStringLiteral("THREADS"), m_profTileThreads,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("CPU %"), m_profTileCpu,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("OFF-CPU"), m_profTileOffCpu,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("PSS MB"), m_profTilePss,
                              nullptr, view), 1);
    layout->addLayout(tiles);

    m_profileSummary = new QLabel(QStringLiteral("--"), view);
    m_profileSummary->setObjectName(QStringLiteral("ddProfileSummary"));
    m_profileSummary->setFont(monoFont(13, true));

    layout->addWidget(makeBanner(QStringLiteral("PROFILES"),
        ui_theme::accent(), view));
    layout->addWidget(makeCard(
        QStringLiteral("PROFILES (threads / off-CPU / memory)"),
        m_profileSummary, view));

    // --- Thread-cpu history (thread-level; the agent cannot sample
    // cross-process threads unprivileged - Crowsnest-own series).
    m_chartProfile = new TimeseriesChart(view);
    m_chartProfile->setUnit(QStringLiteral("Percent"));
    m_chartProfile->setSeriesName(QStringLiteral("crowsnest.profile.cpu"));

    layout->addWidget(makeBanner(QStringLiteral("CPU OVER TIME"),
        ui_theme::banner(), view));
    layout->addWidget(makeChartCard(QStringLiteral("total thread cpu"),
                                    m_chartProfile, view));

    layout->addWidget(makeBanner(QStringLiteral("THREAD DETAIL"),
        ui_theme::warn(), view));
    m_profileThreads = new QLabel(QStringLiteral("--"), view);
    m_profileThreads->setObjectName(QStringLiteral("ddProfileThreads"));
    m_profileThreads->setFont(monoFont(10));
    m_profileThreads->setWordWrap(false);
    layout->addWidget(
        makeCard(QStringLiteral("THREADS (cpu)"), m_profileThreads, view), 1);

    auto *row = new QHBoxLayout;
    row->setSpacing(10);
    m_profileOffCpu = new QLabel(QStringLiteral("--"), view);
    m_profileOffCpu->setObjectName(QStringLiteral("ddProfileOffCpu"));
    m_profileOffCpu->setFont(monoFont(10));
    m_profileOffCpu->setWordWrap(false);
    row->addWidget(
        makeCard(QStringLiteral("OFF-CPU / WAIT"), m_profileOffCpu, view), 1);
    m_profileMemory = new QLabel(QStringLiteral("--"), view);
    m_profileMemory->setObjectName(QStringLiteral("ddProfileMemory"));
    m_profileMemory->setFont(monoFont(10));
    m_profileMemory->setWordWrap(false);
    row->addWidget(
        makeCard(QStringLiteral("MEMORY (PSS)"), m_profileMemory, view), 1);
    layout->addLayout(row, 1);

    m_profileThreads->setMinimumWidth(1);
    m_profileOffCpu->setMinimumWidth(1);
    m_profileMemory->setMinimumWidth(1);

    auto *scroll = new QScrollArea(view);
    scroll->setObjectName(QStringLiteral("ddScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setWidget(content);
    content->setAttribute(Qt::WA_StyledBackground, true);
    auto *outer = new QVBoxLayout(view);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(scroll);
    return view;
}

QWidget *DashboardPanel::buildProcessesView() {
    auto *view = new QWidget(this);
    auto *content = new QWidget(view);
    content->setObjectName(QStringLiteral("ddScrollContent"));
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 12, 12, 8);
    layout->setSpacing(8);

    // --- Fleet totals, one tile per resource axis.
    m_procTileProcs = new QLabel(QStringLiteral("--"), view);
    m_procTileProcs->setObjectName(QStringLiteral("ddProcProcs"));
    m_procTileThreads = new QLabel(QStringLiteral("--"), view);
    m_procTileThreads->setObjectName(QStringLiteral("ddProcThreads"));
    m_procTileFds = new QLabel(QStringLiteral("--"), view);
    m_procTileFds->setObjectName(QStringLiteral("ddProcFds"));
    m_procTileLoad = new QLabel(QStringLiteral("--"), view);
    m_procTileLoad->setObjectName(QStringLiteral("ddProcLoad"));

    auto *tiles = new QHBoxLayout();
    tiles->setSpacing(10);
    tiles->addWidget(makeTile(QStringLiteral("PROCESSES"), m_procTileProcs,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("THREADS"), m_procTileThreads,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("OPEN FDS"), m_procTileFds,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("LOAD 1M"), m_procTileLoad,
                              nullptr, view), 1);
    layout->addLayout(tiles);

    m_procs = new QTreeWidget(view);
    m_procs->setObjectName(QStringLiteral("ddProcs"));
    m_procs->setColumnCount(11);
    m_procs->setHeaderLabels({QStringLiteral("Process"), QStringLiteral("PID"),
                              QStringLiteral("CPU%"), QStringLiteral("NET ↓"),
                              QStringLiteral("NET ↑"), QStringLiteral("DISK ↓"),
                              QStringLiteral("DISK ↑"), QStringLiteral("Threads"),
                              QStringLiteral("FDs"), QStringLiteral("RSS"),
                              QStringLiteral("PORTS")});
    m_procs->setRootIsDecorated(true);
    m_procs->setSelectionMode(QAbstractItemView::SingleSelection);
    m_procs->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_procs->setFocusPolicy(Qt::ClickFocus);
    m_procs->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int i = 1; i < 11; ++i) {
        m_procs->header()->setSectionResizeMode(i, QHeaderView::ResizeToContents);
    }
    connect(m_procs, &QTreeWidget::itemExpanded, this,
            [this](QTreeWidgetItem *item) {
                if (!m_populating) {
                    m_collapsedPids.remove(item->data(0, Qt::UserRole).toInt());
                }
            });
    connect(m_procs, &QTreeWidget::itemCollapsed, this,
            [this](QTreeWidgetItem *item) {
                if (!m_populating) {
                    m_collapsedPids.insert(item->data(0, Qt::UserRole).toInt());
                }
            });

    layout->addWidget(makeBanner(QStringLiteral("PROCESS TREE"),
        ui_theme::accent(), view));
    auto *procBox = new QWidget(view);
    auto *procBoxLayout = new QVBoxLayout(procBox);
    procBoxLayout->setContentsMargins(0, 0, 0, 0);
    procBoxLayout->setSpacing(4);
    m_procNetNote = new QLabel(QStringLiteral("--"), procBox);
    m_procNetNote->setObjectName(QStringLiteral("ddProcNetNote"));
    m_procNetNote->setFont(monoFont(10));
    m_procNetNote->setMinimumWidth(1);
    m_procDiskNote = new QLabel(QStringLiteral("--"), procBox);
    m_procDiskNote->setObjectName(QStringLiteral("ddProcDiskNote"));
    m_procDiskNote->setFont(monoFont(10));
    m_procDiskNote->setMinimumWidth(1);
    // Seven columns open the table; disk, threads and fds are one press away.
    // Eleven equal columns was the "clustered" read: the three that answer
    // "who is using the machine" (CPU, net, RSS, ports) were lost in it.
    auto *columns = new QPushButton(QStringLiteral("MORE COLUMNS"), procBox);
    columns->setObjectName(QStringLiteral("ddProcColumns"));
    columns->setCheckable(true);
    columns->setCursor(Qt::PointingHandCursor);
    columns->setFocusPolicy(Qt::NoFocus);
    columns->setToolTip(QStringLiteral(
        "show disk i/o, threads and fds columns"));
    for (int column : {5, 6, 7, 8}) {
        m_procs->setColumnHidden(column, true);
    }
    connect(columns, &QPushButton::toggled, this, [this, columns](bool more) {
        for (int column : {5, 6, 7, 8}) {
            m_procs->setColumnHidden(column, !more);
        }
        columns->setText(more ? QStringLiteral("FEWER COLUMNS")
                              : QStringLiteral("MORE COLUMNS"));
    });
    m_procHealthyOnly = new QCheckBox(QStringLiteral("HEALTHY ONLY"), procBox);
    m_procHealthyOnly->setObjectName(QStringLiteral("ddProcHealthy"));
    m_procHealthyOnly->setToolTip(QStringLiteral(
        "hide rows below the focused-app CPU / RSS monitor lines"));
    m_procFilterNote = new QLabel(QString(), procBox);
    m_procFilterNote->setObjectName(QStringLiteral("ddProcFilterNote"));
    m_procFilterNote->setFont(monoFont(10));
    m_procFilterNote->setMinimumWidth(1);
    connect(m_procHealthyOnly, &QCheckBox::toggled, this,
            [this](bool checked) {
                m_procFilterActive = checked;
                populateProcessTree(m_lastProcessRows);
            });
    procBoxLayout->addWidget(m_procs, 1);
    procBoxLayout->addWidget(m_procNetNote);
    procBoxLayout->addWidget(m_procDiskNote);
    auto *procControls = new QHBoxLayout;
    procControls->setSpacing(10);
    procControls->addWidget(m_procHealthyOnly);
    procControls->addWidget(columns);
    procControls->addStretch(1);
    procBoxLayout->addLayout(procControls);
    procBoxLayout->addWidget(m_procFilterNote);
    layout->addWidget(makeCard(QStringLiteral("PROCESSES"), procBox, view), 2);

    // --- M78 verbs. htop's model: the row is the target, the panel offers
    // the verbs ("Send signal:", "set IO priority", "Nice value"). Every
    // button states its refusal honestly when the OS or the permissions say
    // no instead of silently doing nothing.
    m_procActionsNote = new QLabel(QStringLiteral("--"), view);
    m_procActionsNote->setObjectName(QStringLiteral("ddProcActionsNote"));
    m_procActionsNote->setFont(monoFont(10));
    m_procActionsNote->setWordWrap(true);
    m_procActionsNote->setMinimumWidth(1);

    auto *signalRow = new QHBoxLayout();
    signalRow->setSpacing(6);
    auto *niceRow = new QHBoxLayout();
    niceRow->setSpacing(6);

    const auto addButton = [&](QHBoxLayout *row, const QString &text,
                               const QString &id, bool enabled) {
        QPushButton *button = makeActionButton(text, id, view);
        button->setEnabled(enabled);
        row->addWidget(button);
        return button;
    };

    addButton(signalRow, QStringLiteral("TERM"), QStringLiteral("term"),
              m_osProcessSignals);
    addButton(signalRow, QStringLiteral("KILL"), QStringLiteral("kill"),
              m_osProcessSignals);
    addButton(signalRow, QStringLiteral("HUP"), QStringLiteral("hup"),
              m_osProcessSignals);
    addButton(signalRow, QStringLiteral("PAUSE"), QStringLiteral("pause"),
              m_osProcessSignals && m_osProcessPause);
    addButton(signalRow, QStringLiteral("RESUME"), QStringLiteral("resume"),
              m_osProcessSignals && m_osProcessPause);
    signalRow->addStretch(1);

    addButton(niceRow, QStringLiteral("NICE +5"), QStringLiteral("nice-up"),
              m_osProcessRenice);
    addButton(niceRow, QStringLiteral("NICE -5"), QStringLiteral("nice-down"),
              m_osProcessRenice);
    addButton(niceRow, QStringLiteral("I/O IDLE"), QStringLiteral("io-idle"),
              m_osProcessIonice);
    addButton(niceRow, QStringLiteral("I/O BE"), QStringLiteral("io-be"),
              m_osProcessIonice);
    addButton(niceRow, QStringLiteral("OOM +500"), QStringLiteral("oom-up"),
              m_osProcessOomScore);
    addButton(niceRow, QStringLiteral("OOM -500"), QStringLiteral("oom-down"),
              m_osProcessOomScore);
    niceRow->addStretch(1);

    m_actionStatus = new QLabel(QStringLiteral("--"), view);
    m_actionStatus->setObjectName(QStringLiteral("ddActionStatus"));
    m_actionStatus->setFont(monoFont(10));
    m_actionStatus->setWordWrap(true);
    m_actionStatus->setMinimumWidth(1);

    auto *actionBox = new QWidget(view);
    auto *actionLayout = new QVBoxLayout(actionBox);
    actionLayout->setContentsMargins(0, 0, 0, 0);
    actionLayout->setSpacing(6);
    actionLayout->addWidget(m_procActionsNote);
    actionLayout->addLayout(signalRow);
    actionLayout->addLayout(niceRow);
    actionLayout->addWidget(m_actionStatus);
    // A section label is not an error: red belongs to a failing state, not to
    // the header over the buttons that would fix it.
    layout->addWidget(makeBanner(QStringLiteral("ACTIONS"),
                                 ui_theme::accent(), view));
    layout->addWidget(makeCard(QStringLiteral("SIGNALS / PRIORITY"),
                               actionBox, view));

    if (!m_osProcessSignals) {
        m_procActionsNote->setText(unsupportedOsText(QStringLiteral("actions")));
    } else {
        QStringList missing;
        if (!m_osProcessIonice) {
            missing.append(QStringLiteral("i/o priority"));
        }
        if (!m_osProcessOomScore) {
            missing.append(QStringLiteral("oom_score_adj"));
        }
        if (!m_osProcessPause) {
            missing.append(QStringLiteral("pause/resume"));
        }
        m_procActionsNote->setText(
            missing.isEmpty()
                ? QStringLiteral("select a row, then a verb; TERM/KILL ask "
                                 "for a second press")
                : QStringLiteral("select a row, then a verb - not available "
                                 "on %1: %2")
                      .arg(m_osName, missing.join(QStringLiteral(", "))));
    }

    // --- CPU / load history (Crowsnest-own fleet counters).
    m_chartProcTotals = new TimeseriesChart(view);
    m_chartProcTotals->setUnit(QStringLiteral("Percent"));
    m_chartProcTotals->setSeriesName(QStringLiteral("crowsnest.procs.cpu"));
    m_chartProcTotals->setSeriesNameB(QStringLiteral("crowsnest.host.load1"));

    layout->addWidget(makeBanner(QStringLiteral("CPU / LOAD"),
        ui_theme::banner(), view));
    layout->addWidget(makeChartCard(QStringLiteral("fleet CPU vs load-1m"),
                                    m_chartProcTotals, view));

    auto *detailRow = new QHBoxLayout();
    detailRow->setSpacing(14);

    m_focusDetail = new QLabel(QStringLiteral("--"), view);
    m_focusDetail->setObjectName(QStringLiteral("ddFocusDetail"));
    m_focusDetail->setFont(monoFont(11));
    m_focusDetail->setWordWrap(true);
    detailRow->addWidget(
        makeCard(QStringLiteral("FOCUSED PROCESS"), m_focusDetail, view), 1);

    m_openFiles = new QLabel(QStringLiteral("--"), view);
    m_openFiles->setObjectName(QStringLiteral("ddOpenFiles"));
    m_openFiles->setFont(monoFont(10));
    m_openFiles->setWordWrap(false);
    detailRow->addWidget(
        makeCard(QStringLiteral("OPEN FILES"), m_openFiles, view), 1);

    layout->addWidget(makeBanner(QStringLiteral("FOCUS DETAIL"),
        ui_theme::warn(), view));
    layout->addLayout(detailRow);

    // Fit the viewport width: width-only clamps (heights stay natural).
    m_focusDetail->setMinimumWidth(1);
    m_openFiles->setMinimumWidth(1);

    auto *scroll = new QScrollArea(view);
    scroll->setObjectName(QStringLiteral("ddScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setWidget(content);
    content->setAttribute(Qt::WA_StyledBackground, true);
    auto *outer = new QVBoxLayout(view);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(scroll);
    return view;
}

QWidget *DashboardPanel::buildMemoryView() {
    auto *view = new QWidget(this);
    auto *content = new QWidget(view);
    content->setObjectName(QStringLiteral("ddScrollContent"));
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 12, 12, 8);
    layout->setSpacing(8);

    // --- Host-fleet tiles + the focused app's RSS anchor; "used" is
    // honest arithmetic (total - available, cache not split yet).
    m_memTileTotal = new QLabel(QStringLiteral("--"), view);
    m_memTileTotal->setObjectName(QStringLiteral("ddMemTileTotal"));
    m_memTileUsed = new QLabel(QStringLiteral("--"), view);
    m_memTileUsed->setObjectName(QStringLiteral("ddMemTileUsed"));
    m_memTileAvail = new QLabel(QStringLiteral("--"), view);
    m_memTileAvail->setObjectName(QStringLiteral("ddMemTileAvail"));
    m_memTileRss = new QLabel(QStringLiteral("--"), view);
    m_memTileRss->setObjectName(QStringLiteral("ddMemTileRss"));

    auto *tiles = new QHBoxLayout();
    tiles->setSpacing(10);
    tiles->addWidget(makeTile(QStringLiteral("HOST TOTAL"), m_memTileTotal,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("HOST USED"), m_memTileUsed,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("HOST AVAIL"), m_memTileAvail,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("APP RSS"), m_memTileRss,
                              nullptr, view), 1);
    layout->addLayout(tiles);

    m_memDetail = new QLabel(QStringLiteral("--"), view);
    m_memDetail->setObjectName(QStringLiteral("ddMemDetail"));
    m_memDetail->setFont(monoFont(12));

    layout->addWidget(makeBanner(QStringLiteral("APP MEMORY"),
        ui_theme::accent(), view));
    layout->addWidget(
        makeCard(QStringLiteral("MEMORY BREAKDOWN"), m_memDetail, view), 1);

    // --- Used vs available history (Crowsnest-own counters).
    m_chartMemPage = new TimeseriesChart(view);
    m_chartMemPage->setUnit(QStringLiteral("GB"));
    m_chartMemPage->setSeriesName(QStringLiteral("crowsnest.mem.used"));
    m_chartMemPage->setSeriesNameB(QStringLiteral("crowsnest.mem.available"));

    layout->addWidget(makeBanner(QStringLiteral("HOST USED / AVAILABLE"),
        ui_theme::banner(), view));
    layout->addWidget(makeChartCard(QStringLiteral("host memory in use vs "
        "available"), m_chartMemPage, view));

    m_memDetail->setMinimumWidth(1);

    auto *scroll = new QScrollArea(view);
    scroll->setObjectName(QStringLiteral("ddScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setWidget(content);
    content->setAttribute(Qt::WA_StyledBackground, true);
    auto *outer = new QVBoxLayout(view);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(scroll);
    return view;
}

QWidget *DashboardPanel::buildNetworkView() {
    auto *view = new QWidget(this);
    auto *content = new QWidget(view);
    content->setObjectName(QStringLiteral("ddScrollContent"));
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 12, 12, 8);
    layout->setSpacing(8);

    // --- Socket-fleet tiles; retrans carries the TCP-health gate.
    m_netTileConns = new QLabel(QStringLiteral("--"), view);
    m_netTileConns->setObjectName(QStringLiteral("ddNetTileConns"));
    m_netTileEstab = new QLabel(QStringLiteral("--"), view);
    m_netTileEstab->setObjectName(QStringLiteral("ddNetTileEstab"));
    m_netTileRetrans = new QLabel(QStringLiteral("--"), view);
    m_netTileRetrans->setObjectName(QStringLiteral("ddNetTileRetrans"));
    m_netTileTx = new QLabel(QStringLiteral("--"), view);
    m_netTileTx->setObjectName(QStringLiteral("ddNetTileTx"));

    auto *tiles = new QHBoxLayout();
    tiles->setSpacing(10);
    tiles->addWidget(makeTile(QStringLiteral("CONNS"), m_netTileConns,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("ESTABLISHED"), m_netTileEstab,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("RETRANS %"), m_netTileRetrans,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("TX KB/S"), m_netTileTx,
                              nullptr, view), 1);
    layout->addLayout(tiles);

    m_net = new QLabel(QStringLiteral("--"), view);
    m_net->setObjectName(QStringLiteral("ddNet"));
    m_net->setFont(monoFont(11));

    layout->addWidget(makeBanner(QStringLiteral("CONNECTIONS (focused app)"),
        ui_theme::accent(), view));
    layout->addWidget(
        makeCard(QStringLiteral("CONNECTIONS"), m_net, view), 2);

    // --- Host throughput (agent-grounded series vocabulary).
    m_chartNetPage = new TimeseriesChart(view);
    m_chartNetPage->setUnit(QStringLiteral("kB/s"));
    m_chartNetPage->setSeriesName(QStringLiteral("system.net.bytes_rcvd"));
    m_chartNetPage->setSeriesNameB(QStringLiteral("system.net.bytes_sent"));

    layout->addWidget(makeBanner(QStringLiteral("THROUGHPUT"),
        ui_theme::banner(), view));
    layout->addWidget(makeChartCard(QStringLiteral("host rx + tx"),
                                    m_chartNetPage, view));

    // --- Machine-wide talkers: per-socket tcp_info byte deltas.
    m_talkerSummary = new QLabel(QStringLiteral("--"), view);
    m_talkerSummary->setObjectName(QStringLiteral("ddTalkerSummary"));
    m_talkerSummary->setFont(monoFont(11, true));
    m_talkerSummary->setMinimumWidth(1);
    m_talkers = new QLabel(QStringLiteral("--"), view);
    m_talkers->setObjectName(QStringLiteral("ddTalkers"));
    m_talkers->setFont(monoFont(10));
    m_talkers->setMinimumWidth(1);

    auto *talkerBox = new QWidget(view);
    auto *talkerLayout = new QVBoxLayout(talkerBox);
    talkerLayout->setContentsMargins(0, 0, 0, 0);
    talkerLayout->setSpacing(4);
    talkerLayout->addWidget(m_talkerSummary);
    talkerLayout->addWidget(m_talkers);

    layout->addWidget(makeBanner(QStringLiteral("TOP TALKERS"),
        ui_theme::warn(), view));
    layout->addWidget(makeCard(QStringLiteral("processes by tcp throughput"),
                               talkerBox, view), 1);

    // --- Which process is talking to where. The same socket table the talkers
    // use, grouped by process and remote endpoint: forty sockets to one host
    // read as one line with a count.
    m_procConns = new QTreeWidget(view);
    m_procConns->setObjectName(QStringLiteral("ddProcConns"));
    m_procConns->setColumnCount(6);
    m_procConns->setHeaderLabels({QStringLiteral("PROCESS"),
                                  QStringLiteral("PID"),
                                  QStringLiteral("PROTO"),
                                  QStringLiteral("REMOTE"),
                                  QStringLiteral("STATE"),
                                  QStringLiteral("COUNT")});
    m_procConns->setRootIsDecorated(false);
    m_procConns->setSelectionMode(QAbstractItemView::NoSelection);
    m_procConns->setFocusPolicy(Qt::NoFocus);
    m_procConns->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int column = 1; column < 6; ++column) {
        m_procConns->header()->setSectionResizeMode(
            column, QHeaderView::ResizeToContents);
    }
    m_procConnsNote = new QLabel(QStringLiteral("--"), view);
    m_procConnsNote->setObjectName(QStringLiteral("ddProcConnsNote"));
    m_procConnsNote->setFont(monoFont(9));
    m_procConnsNote->setWordWrap(true);
    m_procConnsNote->setMinimumWidth(1);

    layout->addWidget(makeBanner(QStringLiteral("CONNECTIONS BY PROCESS"),
        ui_theme::banner(), view));
    layout->addWidget(makeCard(QStringLiteral("process to remote endpoint"),
                               m_procConns, view));
    layout->addWidget(m_procConnsNote);

    // --- Focused-app connection latency trend (netlink tcp_info per tick).
    m_chartConnRtt = new TimeseriesChart(view);
    m_chartConnRtt->setUnit(QStringLiteral("ms"));
    m_chartConnRtt->setSeriesName(QStringLiteral("crowsnest.conn.rtt"));
    layout->addWidget(makeBanner(QStringLiteral("LATENCY (focused)"),
        ui_theme::warn(), view));
    layout->addWidget(makeChartCard(QStringLiteral("avg tcp_info rtt"),
                                    m_chartConnRtt, view));

    auto *row = new QHBoxLayout();
    row->setSpacing(14);
    m_listen = new QLabel(QStringLiteral("--"), view);
    m_listen->setObjectName(QStringLiteral("ddListen"));
    m_listen->setFont(monoFont(10));
    row->addWidget(makeCard(QStringLiteral("LISTENING ENDPOINTS"), m_listen, view), 1);

    m_states = new QLabel(QStringLiteral("--"), view);
    m_states->setObjectName(QStringLiteral("ddStates"));
    m_states->setFont(monoFont(10));
    row->addWidget(makeCard(QStringLiteral("SOCKET STATES"), m_states, view), 1);
    layout->addLayout(row, 1);

    auto *healthRow = new QHBoxLayout();
    healthRow->setSpacing(14);
    m_ifaces = new QLabel(QStringLiteral("--"), view);
    m_ifaces->setObjectName(QStringLiteral("ddIfaces"));
    m_ifaces->setFont(monoFont(10));
    healthRow->addWidget(
        makeCard(QStringLiteral("INTERFACES"), m_ifaces, view), 1);

    auto *tcpBox = new QWidget(view);
    auto *tcpLayout = new QVBoxLayout(tcpBox);
    tcpLayout->setContentsMargins(0, 0, 0, 0);
    tcpLayout->setSpacing(4);
    m_tcpSummary = new QLabel(QStringLiteral("--"), tcpBox);
    m_tcpSummary->setObjectName(QStringLiteral("ddTcpSummary"));
    m_tcpSummary->setFont(monoFont(11, true));
    m_tcp = new QLabel(QStringLiteral("--"), tcpBox);
    m_tcp->setObjectName(QStringLiteral("ddTcp"));
    m_tcp->setFont(monoFont(10));
    m_tcp->setWordWrap(false);
    tcpLayout->addWidget(m_tcpSummary);
    tcpLayout->addWidget(m_tcp);
    healthRow->addWidget(
        makeCard(QStringLiteral("TCP HEALTH"), tcpBox, view), 1);
    layout->addLayout(healthRow, 1);

    auto *tlsBox = new QWidget(view);
    auto *tlsLayout = new QVBoxLayout(tlsBox);
    tlsLayout->setContentsMargins(0, 0, 0, 0);
    tlsLayout->setSpacing(4);
    m_tlsSummary = new QLabel(QStringLiteral("--"), tlsBox);
    m_tlsSummary->setObjectName(QStringLiteral("ddTlsSummary"));
    m_tlsSummary->setFont(monoFont(11, true));
    m_tls = new QLabel(QStringLiteral("--"), tlsBox);
    m_tls->setObjectName(QStringLiteral("ddTls"));
    m_tls->setFont(monoFont(10));
    m_tls->setWordWrap(false);
    tlsLayout->addWidget(m_tlsSummary);
    tlsLayout->addWidget(m_tls);
    layout->addWidget(
        makeCard(QStringLiteral("TLS CERTIFICATES"), tlsBox, view), 1);

    m_net->setMinimumWidth(1);
    m_listen->setMinimumWidth(1);
    m_states->setMinimumWidth(1);
    m_ifaces->setMinimumWidth(1);
    m_tcp->setMinimumWidth(1);
    m_tls->setMinimumWidth(1);

    auto *scroll = new QScrollArea(view);
    scroll->setObjectName(QStringLiteral("ddScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setWidget(content);
    content->setAttribute(Qt::WA_StyledBackground, true);
    auto *outer = new QVBoxLayout(view);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(scroll);
    return view;
}

QWidget *DashboardPanel::buildNetworkPathView() {
    auto *view = new QWidget(this);
    auto *content = new QWidget(view);
    content->setObjectName(QStringLiteral("ddScrollContent"));
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 12, 12, 8);
    layout->setSpacing(8);

    // --- Probe tiles; loss colored red when any hop drops.
    m_pathTileTargets = new QLabel(QStringLiteral("--"), view);
    m_pathTileTargets->setObjectName(QStringLiteral("ddPathTileTargets"));
    m_pathTileHops = new QLabel(QStringLiteral("--"), view);
    m_pathTileHops->setObjectName(QStringLiteral("ddPathTileHops"));
    m_pathTileLoss = new QLabel(QStringLiteral("--"), view);
    m_pathTileLoss->setObjectName(QStringLiteral("ddPathTileLoss"));
    m_pathTileRtt = new QLabel(QStringLiteral("--"), view);
    m_pathTileRtt->setObjectName(QStringLiteral("ddPathTileRtt"));

    auto *tiles = new QHBoxLayout();
    tiles->setSpacing(10);
    tiles->addWidget(makeTile(QStringLiteral("TARGETS"), m_pathTileTargets,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("HOPS"), m_pathTileHops,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("LOSS MAX"), m_pathTileLoss,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("RTT AVG"), m_pathTileRtt,
                              nullptr, view), 1);
    layout->addLayout(tiles);

    m_pathSummary = new QLabel(QStringLiteral("--"), view);
    m_pathSummary->setObjectName(QStringLiteral("ddPathSummary"));
    m_pathSummary->setFont(monoFont(13, true));

    m_pathTargets = new QLabel(QStringLiteral("--"), view);
    m_pathTargets->setObjectName(QStringLiteral("ddPathTargets"));
    m_pathTargets->setFont(monoFont(10));
    m_pathTargets->setWordWrap(false);

    m_pathHops = new QTreeWidget(view);
    m_pathHops->setObjectName(QStringLiteral("ddPathHops"));
    m_pathHops->setColumnCount(9);
    m_pathHops->setHeaderLabels(
        {QStringLiteral("#"), QStringLiteral("Host"), QStringLiteral("Loss%"),
         QStringLiteral("Snt"), QStringLiteral("Last"), QStringLiteral("Avg"),
         QStringLiteral("Best"), QStringLiteral("Wrst"), QStringLiteral("StDev")});
    m_pathHops->setRootIsDecorated(false);
    m_pathHops->setSelectionMode(QAbstractItemView::NoSelection);
    m_pathHops->setFocusPolicy(Qt::NoFocus);
    m_pathHops->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    for (int i = 0; i < 9; ++i) {
        if (i != 1) {
            m_pathHops->header()->setSectionResizeMode(i,
                                                       QHeaderView::ResizeToContents);
        }
    }

    layout->addWidget(makeBanner(QStringLiteral("NETWORK PATH"),
        ui_theme::accent(), view));
    layout->addWidget(
        makeCard(QStringLiteral("NETWORK PATH (mtr)"), m_pathSummary, view), 1);
    layout->addWidget(
        makeCard(QStringLiteral("TARGETS"), m_pathTargets, view), 1);

    // --- End-to-end latency history (mtr final-hop avg; Crowsnest-own
    // counter - the runner is local mtr, the agent ships no equivalent).
    m_chartPath = new TimeseriesChart(view);
    m_chartPath->setUnit(QStringLiteral("ms"));
    m_chartPath->setSeriesName(QStringLiteral("crowsnest.path.rtt"));

    layout->addWidget(makeBanner(QStringLiteral("LATENCY OVER TIME"),
        ui_theme::banner(), view));
    layout->addWidget(makeChartCard(QStringLiteral("end-to-end avg RTT"),
                                    m_chartPath, view));

    layout->addWidget(makeBanner(QStringLiteral("HOP TABLE"),
        ui_theme::warn(), view));
    layout->addWidget(makeCard(QStringLiteral("HOPS"), m_pathHops, view), 2);

    m_pathSummary->setMinimumWidth(1);
    m_pathTargets->setMinimumWidth(1);

    auto *scroll = new QScrollArea(view);
    scroll->setObjectName(QStringLiteral("ddScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setWidget(content);
    content->setAttribute(Qt::WA_StyledBackground, true);
    auto *outer = new QVBoxLayout(view);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(scroll);
    return view;
}

QWidget *DashboardPanel::buildContainersView() {
    auto *view = new QWidget(this);
    auto *content = new QWidget(view);
    content->setObjectName(QStringLiteral("ddScrollContent"));
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 12, 12, 8);
    layout->setSpacing(8);

    // --- Container-fleet tiles; CGROUP MEM is the focused app's cgroup.
    m_dockTileRun = new QLabel(QStringLiteral("--"), view);
    m_dockTileRun->setObjectName(QStringLiteral("ddDockRun"));
    m_dockTileIssues = new QLabel(QStringLiteral("--"), view);
    m_dockTileIssues->setObjectName(QStringLiteral("ddDockIssues"));
    m_dockTileTotal = new QLabel(QStringLiteral("--"), view);
    m_dockTileTotal->setObjectName(QStringLiteral("ddDockTotal"));
    m_dockTileCgMem = new QLabel(QStringLiteral("--"), view);
    m_dockTileCgMem->setObjectName(QStringLiteral("ddDockCgMem"));

    auto *tiles = new QHBoxLayout();
    tiles->setSpacing(10);
    tiles->addWidget(makeTile(QStringLiteral("RUNNING"), m_dockTileRun,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("ISSUES"), m_dockTileIssues,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("CONTAINERS"), m_dockTileTotal,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("CGROUP MEM"), m_dockTileCgMem,
                              nullptr, view), 1);
    layout->addLayout(tiles);

    m_dockerTable = new QTreeWidget(view);
    m_dockerTable->setObjectName(QStringLiteral("ddDockerTable"));
    m_dockerTable->setColumnCount(9);
    m_dockerTable->setHeaderLabels({QStringLiteral("Container"),
                                    QStringLiteral("Image"),
                                    QStringLiteral("State"),
                                    QStringLiteral("Status"),
                                    QStringLiteral("CPU %"),
                                    QStringLiteral("MEM USAGE"),
                                    QStringLiteral("NET I/O"),
                                    QStringLiteral("PIDS"),
                                    QStringLiteral("IDLE")});
    m_dockerTable->setRootIsDecorated(false);
    m_dockerTable->setSelectionMode(QAbstractItemView::NoSelection);
    m_dockerTable->setFocusPolicy(Qt::NoFocus);
    m_dockerTable->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_dockerTable->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    for (int i = 2; i < 9; ++i) {
        m_dockerTable->header()->setSectionResizeMode(i, QHeaderView::ResizeToContents);
    }

    // --- Docker inventory + running-count history.
    layout->addWidget(makeBanner(QStringLiteral("DOCKER"),
        ui_theme::accent(), view));
    layout->addWidget(
        makeCard(QStringLiteral("CONTAINERS"), m_dockerTable, view), 2);

    // --- M78 lifecycle verbs, same Engine API the shipped docker CLI uses.
    m_containerPick = new QComboBox(view);
    m_containerPick->setObjectName(QStringLiteral("ddContainerPick"));
    m_containerPick->setFont(monoFont(10));
    m_containerPick->setMinimumWidth(1);

    m_containerStart = new QPushButton(QStringLiteral("START"), view);
    m_containerStart->setObjectName(QStringLiteral("ddActionBtn"));
    m_containerStop = new QPushButton(QStringLiteral("STOP"), view);
    m_containerStop->setObjectName(QStringLiteral("ddActionBtn"));
    m_containerRestart = new QPushButton(QStringLiteral("RESTART"), view);
    m_containerRestart->setObjectName(QStringLiteral("ddActionBtn"));
    for (QPushButton *button :
         {m_containerStart, m_containerStop, m_containerRestart}) {
        button->setFont(monoFont(10));
        button->setCursor(Qt::PointingHandCursor);
        button->setEnabled(false);
    }

    const auto emitContainer = [this](const QString &verb) {
        if (m_containerPick == nullptr) {
            return;
        }
        const QString id = m_containerPick->currentData().toString();
        if (id.isEmpty()) {
            return;
        }
        emit containerActionRequested(id, verb);
    };
    connect(m_containerStart, &QPushButton::clicked, this,
            [emitContainer]() { emitContainer(QStringLiteral("start")); });
    connect(m_containerStop, &QPushButton::clicked, this,
            [emitContainer]() { emitContainer(QStringLiteral("stop")); });
    connect(m_containerRestart, &QPushButton::clicked, this,
            [emitContainer]() { emitContainer(QStringLiteral("restart")); });

    m_containerStatus = new QLabel(QStringLiteral("--"), view);
    m_containerStatus->setObjectName(QStringLiteral("ddContainerStatus"));
    m_containerStatus->setFont(monoFont(10));
    m_containerStatus->setWordWrap(true);
    m_containerStatus->setMinimumWidth(1);
    m_containerActionsNote = new QLabel(QStringLiteral("--"), view);
    m_containerActionsNote->setObjectName(QStringLiteral("ddContainerActionsNote"));
    m_containerActionsNote->setFont(monoFont(10));
    m_containerActionsNote->setWordWrap(true);
    m_containerActionsNote->setMinimumWidth(1);
    m_containerActionsNote->setText(QStringLiteral(
        "start/stop/restart go through the local Docker Engine API; the "
        "next poll shows the new state"));

    auto *containerPickRow = new QHBoxLayout();
    containerPickRow->setSpacing(6);
    containerPickRow->addWidget(m_containerPick, 1);
    containerPickRow->addWidget(m_containerStart);
    containerPickRow->addWidget(m_containerStop);
    containerPickRow->addWidget(m_containerRestart);

    auto *containerActionBox = new QWidget(view);
    auto *containerActionLayout = new QVBoxLayout(containerActionBox);
    containerActionLayout->setContentsMargins(0, 0, 0, 0);
    containerActionLayout->setSpacing(6);
    containerActionLayout->addLayout(containerPickRow);
    containerActionLayout->addWidget(m_containerActionsNote);
    containerActionLayout->addWidget(m_containerStatus);

    layout->addWidget(makeBanner(QStringLiteral("LIFECYCLE"),
                                 ui_theme::banner(), view));
    layout->addWidget(makeCard(QStringLiteral("CONTAINER ACTIONS"),
                               containerActionBox, view));

    // --- Running-count history (Crowsnest-own counter).
    m_chartDocker = new TimeseriesChart(view);
    m_chartDocker->setUnit(QStringLiteral("Count"));
    m_chartDocker->setSeriesName(QStringLiteral("crowsnest.docker.running"));
    m_chartDocker->setIntegerAxis(true);

    layout->addWidget(makeBanner(QStringLiteral("RUNNING OVER TIME"),
        ui_theme::banner(), view));
    layout->addWidget(makeChartCard(QStringLiteral("running containers"),
                                    m_chartDocker, view));

    // --- Docker diagnosis (state text already carries the summary).
    m_docker = new QLabel(QStringLiteral("--"), view);
    m_docker->setObjectName(QStringLiteral("ddDocker"));
    m_docker->setFont(monoFont(11));
    m_docker->setWordWrap(true);

    layout->addWidget(makeBanner(QStringLiteral("DIAGNOSIS"),
        ui_theme::warn(), view));
    layout->addWidget(makeCard(QStringLiteral("ISSUES"), m_docker, view), 1);

    // --- Focused-app cgroup memory limits (kept card from the old page).
    m_cgroup = new QLabel(QStringLiteral("--"), view);
    m_cgroup->setObjectName(QStringLiteral("ddCgroup"));
    m_cgroup->setFont(monoFont(11));
    m_cgroup->setWordWrap(true);

    layout->addWidget(makeBanner(QStringLiteral("CGROUP"),
        ui_theme::banner(), view));
    layout->addWidget(makeCard(QStringLiteral("CGROUP"), m_cgroup, view), 1);

    m_docker->setMinimumWidth(1);
    m_cgroup->setMinimumWidth(1);

    auto *scroll = new QScrollArea(view);
    scroll->setObjectName(QStringLiteral("ddScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setWidget(content);
    content->setAttribute(Qt::WA_StyledBackground, true);
    auto *outer = new QVBoxLayout(view);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(scroll);
    return view;
}

QWidget *DashboardPanel::buildKubernetesView() {
    auto *view = new QWidget(this);
    auto *content = new QWidget(view);
    content->setObjectName(QStringLiteral("ddScrollContent"));
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 12, 12, 8);
    layout->setSpacing(8);

    // --- Cluster tiles; cost per month rides the OpenCost model (M17).
    m_kubeTilePods = new QLabel(QStringLiteral("--"), view);
    m_kubeTilePods->setObjectName(QStringLiteral("ddKubeTilePods"));
    m_kubeTileIssues = new QLabel(QStringLiteral("--"), view);
    m_kubeTileIssues->setObjectName(QStringLiteral("ddKubeTileIssues"));
    m_kubeTileDeploys = new QLabel(QStringLiteral("--"), view);
    m_kubeTileDeploys->setObjectName(QStringLiteral("ddKubeTileDeploys"));
    m_kubeTileCost = new QLabel(QStringLiteral("--"), view);
    m_kubeTileCost->setObjectName(QStringLiteral("ddKubeTileCost"));

    auto *tiles = new QHBoxLayout();
    tiles->setSpacing(10);
    tiles->addWidget(makeTile(QStringLiteral("PODS"), m_kubeTilePods,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("ISSUES"), m_kubeTileIssues,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("DEPLOYMENTS"),
                              m_kubeTileDeploys, nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("COST / MONTH"), m_kubeTileCost,
                              nullptr, view), 1);
    layout->addLayout(tiles);

    m_kubePods = new QTreeWidget(view);
    m_kubePods->setObjectName(QStringLiteral("ddKubePods"));
    m_kubePods->setColumnCount(6);
    m_kubePods->setHeaderLabels({QStringLiteral("Pod"), QStringLiteral("Namespace"),
                                 QStringLiteral("Phase"), QStringLiteral("Restarts"),
                                 QStringLiteral("CPU"), QStringLiteral("MEM")});
    m_kubePods->setRootIsDecorated(false);
    m_kubePods->setSelectionMode(QAbstractItemView::NoSelection);
    m_kubePods->setFocusPolicy(Qt::NoFocus);
    m_kubePods->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int i = 1; i < 6; ++i) {
        m_kubePods->header()->setSectionResizeMode(i, QHeaderView::ResizeToContents);
    }

    m_kubeDeploys = new QTreeWidget(view);
    m_kubeDeploys->setObjectName(QStringLiteral("ddKubeDeploys"));
    m_kubeDeploys->setColumnCount(3);
    m_kubeDeploys->setHeaderLabels({QStringLiteral("Deployment"),
                                    QStringLiteral("Namespace"),
                                    QStringLiteral("Ready")});
    m_kubeDeploys->setRootIsDecorated(false);
    m_kubeDeploys->setSelectionMode(QAbstractItemView::NoSelection);
    m_kubeDeploys->setFocusPolicy(Qt::NoFocus);
    m_kubeDeploys->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int i = 1; i < 3; ++i) {
        m_kubeDeploys->header()->setSectionResizeMode(i, QHeaderView::ResizeToContents);
    }

    m_kubeSummary = new QLabel(QStringLiteral("--"), view);
    m_kubeSummary->setObjectName(QStringLiteral("ddKubeSummary"));
    m_kubeSummary->setFont(monoFont(12, true));

    layout->addWidget(makeBanner(QStringLiteral("WORKLOADS"),
        ui_theme::accent(), view));
    layout->addWidget(
        makeCard(QStringLiteral("CLUSTER"), m_kubeSummary, view));

    // M90: which kubeconfig context the tables describe, and what else the
    // file offers - the page never pretends there is one cluster.
    m_kubeContexts = new QLabel(QStringLiteral("--"), view);
    m_kubeContexts->setObjectName(QStringLiteral("ddKubeContexts"));
    m_kubeContexts->setFont(monoFont(9));
    m_kubeContexts->setWordWrap(true);
    m_kubeContexts->setMinimumWidth(1);
    layout->addWidget(m_kubeContexts);

    m_kubePods->setColumnWidth(0, 150);
    layout->addWidget(
        makeCard(QStringLiteral("PODS"), m_kubePods, view), 1);
    layout->addWidget(
        makeCard(QStringLiteral("DEPLOYMENTS"), m_kubeDeploys, view), 1);
    m_kubeDeploys->setColumnWidth(0, 150);

    // --- Rail-count history (Crowsnest-own counter).
    m_chartKube = new TimeseriesChart(view);
    m_chartKube->setUnit(QStringLiteral("Count"));
    m_chartKube->setSeriesName(QStringLiteral("crowsnest.kube.pods"));
    m_chartKube->setIntegerAxis(true);

    layout->addWidget(makeBanner(QStringLiteral("PODS OVER TIME"),
        ui_theme::banner(), view));
    layout->addWidget(makeChartCard(QStringLiteral("pods on cluster"),
                                    m_chartKube, view));

    m_nodes = new QLabel(QStringLiteral("--"), view);
    m_nodes->setObjectName(QStringLiteral("ddNodes"));
    m_nodes->setFont(monoFont(10));
    m_nodes->setWordWrap(false);

    m_kubeEvents = new QLabel(QStringLiteral("--"), view);
    m_kubeEvents->setObjectName(QStringLiteral("ddKubeEvents"));
    m_kubeEvents->setFont(monoFont(10));
    m_kubeEvents->setWordWrap(false);

    layout->addWidget(makeBanner(QStringLiteral("CLUSTER HEALTH"),
        ui_theme::warn(), view));
    auto *healthRow = new QHBoxLayout();
    healthRow->setSpacing(14);
    healthRow->addWidget(makeCard(QStringLiteral("NODES"), m_nodes, view), 1);
    healthRow->addWidget(
        makeCard(QStringLiteral("EVENTS (warnings)"), m_kubeEvents, view), 1);
    layout->addLayout(healthRow, 1);

    m_kubeDiagnosis = new QLabel(QStringLiteral("--"), view);
    m_kubeDiagnosis->setObjectName(QStringLiteral("ddKubeDiagnosis"));
    m_kubeDiagnosis->setFont(monoFont(10));
    m_kubeDiagnosis->setWordWrap(false);

    m_kubeTimeline = new QLabel(QStringLiteral("--"), view);
    m_kubeTimeline->setObjectName(QStringLiteral("ddKubeTimeline"));
    m_kubeTimeline->setFont(monoFont(10));
    m_kubeTimeline->setWordWrap(false);

    auto *insight = new QHBoxLayout();
    insight->setSpacing(14);
    insight->addWidget(
        makeCard(QStringLiteral("DIAGNOSIS (why broken)"), m_kubeDiagnosis, view), 1);
    insight->addWidget(
        makeCard(QStringLiteral("CHANGE TIMELINE"), m_kubeTimeline, view), 1);
    layout->addLayout(insight, 1);

    m_deprecations = new QLabel(QStringLiteral("--"), view);
    m_deprecations->setObjectName(QStringLiteral("ddDeprecations"));
    m_deprecations->setFont(monoFont(10));
    m_deprecations->setWordWrap(false);
    layout->addWidget(
        makeCard(QStringLiteral("DEPRECATED / REMOVED APIs"), m_deprecations, view), 1);

    for (QLabel *label : {m_nodes, m_kubeEvents, m_kubeDiagnosis,
                          m_kubeTimeline, m_deprecations}) {
        label->setMinimumWidth(1);
    }

    auto *scroll = new QScrollArea(view);
    scroll->setObjectName(QStringLiteral("ddScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setWidget(content);
    content->setAttribute(Qt::WA_StyledBackground, true);
    auto *outer = new QVBoxLayout(view);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(scroll);
    return view;
}

QWidget *DashboardPanel::buildServicesView() {
    auto *view = new QWidget(this);
    auto *content = new QWidget(view);
    content->setObjectName(QStringLiteral("ddScrollContent"));
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 12, 12, 8);
    layout->setSpacing(8);

    // --- Unit health tiles; failed counts colored red while > 0.
    m_svcTileRunning = new QLabel(QStringLiteral("--"), view);
    m_svcTileRunning->setObjectName(QStringLiteral("ddSvcTileRunning"));
    m_svcTileFailed = new QLabel(QStringLiteral("--"), view);
    m_svcTileFailed->setObjectName(QStringLiteral("ddSvcTileFailed"));
    m_svcTileUnits = new QLabel(QStringLiteral("--"), view);
    m_svcTileUnits->setObjectName(QStringLiteral("ddSvcTileUnits"));
    m_svcTileChanges = new QLabel(QStringLiteral("--"), view);
    m_svcTileChanges->setObjectName(QStringLiteral("ddSvcTileChanges"));

    auto *tiles = new QHBoxLayout();
    tiles->setSpacing(10);
    tiles->addWidget(makeTile(QStringLiteral("RUNNING"), m_svcTileRunning,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("FAILED"), m_svcTileFailed,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("UNITS"), m_svcTileUnits,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("CHANGES"), m_svcTileChanges,
                              nullptr, view), 1);
    layout->addLayout(tiles);

    m_servicesSummary = new QLabel(QStringLiteral("--"), view);
    m_servicesSummary->setObjectName(QStringLiteral("ddServicesSummary"));
    m_servicesSummary->setFont(monoFont(12, true));

    m_services = new QLabel(QStringLiteral("--"), view);
    m_services->setObjectName(QStringLiteral("ddServices"));
    m_services->setFont(monoFont(10));
    m_services->setWordWrap(false);

    m_servicesChanges = new QLabel(QStringLiteral("--"), view);
    m_servicesChanges->setObjectName(QStringLiteral("ddServicesChanges"));
    m_servicesChanges->setFont(monoFont(10));
    m_servicesChanges->setWordWrap(false);

    layout->addWidget(makeBanner(QStringLiteral("SYSTEM SERVICES"),
        ui_theme::accent(), view));
    layout->addWidget(
        makeCard(QStringLiteral("SYSTEMD"), m_servicesSummary, view));
    layout->addWidget(
        makeCard(QStringLiteral("SERVICES"), m_services, view), 2);

    // --- M78 restart verb: the supervisor's own restart path, not a fresh
    // install of the unit (systemctl restart / launchctl kickstart -k / SCM).
    m_servicePick = new QComboBox(view);
    m_servicePick->setObjectName(QStringLiteral("ddServicePick"));
    m_servicePick->setFont(monoFont(10));
    m_servicePick->setMinimumWidth(1);
    m_serviceRestart = new QPushButton(QStringLiteral("RESTART"), view);
    m_serviceRestart->setObjectName(QStringLiteral("ddActionBtn"));
    m_serviceRestart->setFont(monoFont(10));
    m_serviceRestart->setCursor(Qt::PointingHandCursor);
    m_serviceRestart->setEnabled(false);
    connect(m_serviceRestart, &QPushButton::clicked, this, [this]() {
        if (m_servicePick == nullptr) {
            return;
        }
        const QString unit = m_servicePick->currentText();
        if (!unit.isEmpty()) {
            emit serviceRestartRequested(unit);
        }
    });

    m_serviceStatus = new QLabel(QStringLiteral("--"), view);
    m_serviceStatus->setObjectName(QStringLiteral("ddServiceStatus"));
    m_serviceStatus->setFont(monoFont(10));
    m_serviceStatus->setWordWrap(true);
    m_serviceStatus->setMinimumWidth(1);
    m_serviceActionsNote = new QLabel(QStringLiteral("--"), view);
    m_serviceActionsNote->setObjectName(QStringLiteral("ddServiceActionsNote"));
    m_serviceActionsNote->setFont(monoFont(10));
    m_serviceActionsNote->setWordWrap(true);
    m_serviceActionsNote->setMinimumWidth(1);
    m_serviceActionsNote->setText(
        m_osName == QStringLiteral("windows")
            ? QStringLiteral("restart stops and starts the service through "
                             "the Windows service manager")
            : m_osName == QStringLiteral("macos")
                  ? QStringLiteral("restart uses launchctl kickstart -k for "
                                   "the selected label")
                  : QStringLiteral("restart uses systemctl restart for the "
                                   "selected unit"));

    auto *servicePickRow = new QHBoxLayout();
    servicePickRow->setSpacing(6);
    servicePickRow->addWidget(m_servicePick, 1);
    servicePickRow->addWidget(m_serviceRestart);

    auto *serviceActionBox = new QWidget(view);
    auto *serviceActionLayout = new QVBoxLayout(serviceActionBox);
    serviceActionLayout->setContentsMargins(0, 0, 0, 0);
    serviceActionLayout->setSpacing(6);
    serviceActionLayout->addLayout(servicePickRow);
    serviceActionLayout->addWidget(m_serviceActionsNote);
    serviceActionLayout->addWidget(m_serviceStatus);

    layout->addWidget(makeBanner(QStringLiteral("UNIT ACTIONS"),
                                 ui_theme::accent(), view));
    layout->addWidget(makeCard(QStringLiteral("RESTART UNIT"),
                               serviceActionBox, view));

    layout->addWidget(makeBanner(QStringLiteral("CHANGE TIMELINE"),
        ui_theme::warn(), view));
    layout->addWidget(
        makeCard(QStringLiteral("CHANGES (restarts)"), m_servicesChanges, view), 1);

    m_services->setMinimumWidth(1);
    m_servicesChanges->setMinimumWidth(1);

    auto *scroll = new QScrollArea(view);
    scroll->setObjectName(QStringLiteral("ddScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setWidget(content);
    content->setAttribute(Qt::WA_StyledBackground, true);
    auto *outer = new QVBoxLayout(view);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(scroll);
    return view;
}

QWidget *DashboardPanel::buildDependenciesView() {
    auto *view = new QWidget(this);
    auto *content = new QWidget(view);
    content->setObjectName(QStringLiteral("ddScrollContent"));
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 12, 12, 8);
    layout->setSpacing(8);

    // --- Library tiles: the SBOM (M23) resolves deps to packages.
    m_depTileLibs = new QLabel(QStringLiteral("--"), view);
    m_depTileLibs->setObjectName(QStringLiteral("ddDepTileLibs"));
    m_depTilePkg = new QLabel(QStringLiteral("--"), view);
    m_depTilePkg->setObjectName(QStringLiteral("ddDepTilePkg"));
    m_depTileUnmapped = new QLabel(QStringLiteral("--"), view);
    m_depTileUnmapped->setObjectName(QStringLiteral("ddDepTileUnmapped"));
    m_depTileRatio = new QLabel(QStringLiteral("--"), view);
    m_depTileRatio->setObjectName(QStringLiteral("ddDepTileRatio"));

    auto *tiles = new QHBoxLayout();
    tiles->setSpacing(10);
    tiles->addWidget(makeTile(QStringLiteral("LIBRARIES"),
                              m_depTileLibs, nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("PACKAGES"), m_depTilePkg,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("UNMAPPED"),
                              m_depTileUnmapped, nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("RESOLVED"), m_depTileRatio,
                              nullptr, view), 1);
    layout->addLayout(tiles);

    m_deps = new QLabel(QStringLiteral("--"), view);
    m_deps->setObjectName(QStringLiteral("ddDeps"));
    m_deps->setFont(monoFont(10));
    m_deps->setWordWrap(false);

    layout->addWidget(makeBanner(QStringLiteral("SHARED LIBRARIES"),
        ui_theme::accent(), view));
    layout->addWidget(
        makeCard(QStringLiteral("SHARED LIBRARIES (focused process)"), m_deps, view),
        1);

    m_deps->setMinimumWidth(1);

    auto *scroll = new QScrollArea(view);
    scroll->setObjectName(QStringLiteral("ddScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setWidget(content);
    content->setAttribute(Qt::WA_StyledBackground, true);
    auto *outer = new QVBoxLayout(view);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(scroll);
    return view;
}

QWidget *DashboardPanel::buildEndpointsView() {
    auto *view = new QWidget(this);
    auto *content = new QWidget(view);
    content->setObjectName(QStringLiteral("ddScrollContent"));
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 12, 12, 8);
    layout->setSpacing(8);

    // --- Exposure tiles (M12 model: local vs public + db detection).
    m_epTileTotal = new QLabel(QStringLiteral("--"), view);
    m_epTileTotal->setObjectName(QStringLiteral("ddEpTileTotal"));
    m_epTilePublic = new QLabel(QStringLiteral("--"), view);
    m_epTilePublic->setObjectName(QStringLiteral("ddEpTilePublic"));
    m_epTileLocal = new QLabel(QStringLiteral("--"), view);
    m_epTileLocal->setObjectName(QStringLiteral("ddEpTileLocal"));
    m_epTileDb = new QLabel(QStringLiteral("--"), view);
    m_epTileDb->setObjectName(QStringLiteral("ddEpTileDb"));

    auto *tiles = new QHBoxLayout();
    tiles->setSpacing(10);
    tiles->addWidget(makeTile(QStringLiteral("ENDPOINTS"), m_epTileTotal,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("PUBLIC"), m_epTilePublic,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("LOCAL"), m_epTileLocal,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("DATABASES"), m_epTileDb,
                              nullptr, view), 1);
    layout->addLayout(tiles);

    m_endpoints = new QLabel(QStringLiteral("--"), view);
    m_endpoints->setObjectName(QStringLiteral("ddEndpoints"));
    m_endpoints->setFont(monoFont(10));
    m_endpoints->setWordWrap(false);

    layout->addWidget(makeBanner(QStringLiteral("LISTENING ENDPOINTS"),
        ui_theme::accent(), view));
    layout->addWidget(
        makeCard(QStringLiteral("LISTENING ENDPOINTS (host)"), m_endpoints, view),
        1);

    m_endpoints->setMinimumWidth(1);

    auto *scroll = new QScrollArea(view);
    scroll->setObjectName(QStringLiteral("ddScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setWidget(content);
    content->setAttribute(Qt::WA_StyledBackground, true);
    auto *outer = new QVBoxLayout(view);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(scroll);
    return view;
}

QWidget *DashboardPanel::buildSyntheticView() {
    auto *view = new QWidget(this);
    auto *content = new QWidget(view);
    content->setObjectName(QStringLiteral("ddScrollContent"));
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 12, 12, 8);
    layout->setSpacing(8);

    // --- Probe tiles; down count red while > 0.
    m_synTileChecks = new QLabel(QStringLiteral("--"), view);
    m_synTileChecks->setObjectName(QStringLiteral("ddSynTileChecks"));
    m_synTileUp = new QLabel(QStringLiteral("--"), view);
    m_synTileUp->setObjectName(QStringLiteral("ddSynTileUp"));
    m_synTileDown = new QLabel(QStringLiteral("--"), view);
    m_synTileDown->setObjectName(QStringLiteral("ddSynTileDown"));
    m_synTileAvg = new QLabel(QStringLiteral("--"), view);
    m_synTileAvg->setObjectName(QStringLiteral("ddSynTileAvg"));

    auto *tiles = new QHBoxLayout();
    tiles->setSpacing(10);
    tiles->addWidget(makeTile(QStringLiteral("CHECKS"), m_synTileChecks,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("UP"), m_synTileUp,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("DOWN"), m_synTileDown,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("AVG MS"), m_synTileAvg,
                              nullptr, view), 1);
    layout->addLayout(tiles);

    m_syntheticSummary = new QLabel(QStringLiteral("--"), view);
    m_syntheticSummary->setObjectName(QStringLiteral("ddSyntheticSummary"));
    m_syntheticSummary->setFont(monoFont(12, true));

    m_synthetic = new QLabel(QStringLiteral("--"), view);
    m_synthetic->setObjectName(QStringLiteral("ddSynthetic"));
    m_synthetic->setFont(monoFont(10));
    m_synthetic->setWordWrap(false);

    layout->addWidget(makeBanner(QStringLiteral("SYNTHETIC CHECKS"),
        ui_theme::accent(), view));
    layout->addWidget(
        makeCard(QStringLiteral("SYNTHETIC"), m_syntheticSummary, view));

    // --- Latency history (probe avg; Crowsnest-own series - the agent's
    // synthetic tests are SaaS-scheduled, no shipped metric name).
    m_chartSynthetic = new TimeseriesChart(view);
    m_chartSynthetic->setUnit(QStringLiteral("Milliseconds"));
    m_chartSynthetic->setSeriesName(QStringLiteral("crowsnest.synthetic.duration"));

    layout->addWidget(makeBanner(QStringLiteral("LATENCY"),
        ui_theme::banner(), view));
    layout->addWidget(makeChartCard(QStringLiteral("probe avg duration"),
                                    m_chartSynthetic, view));

    layout->addWidget(makeBanner(QStringLiteral("HTTP CHECKS"),
        ui_theme::warn(), view));
    layout->addWidget(makeCard(QStringLiteral("HTTP CHECKS"), m_synthetic, view), 2);

    m_synthetic->setMinimumWidth(1);

    auto *scroll = new QScrollArea(view);
    scroll->setObjectName(QStringLiteral("ddScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setWidget(content);
    content->setAttribute(Qt::WA_StyledBackground, true);
    auto *outer = new QVBoxLayout(view);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(scroll);
    return view;
}

QWidget *DashboardPanel::buildInstrumentationView() {
    auto *view = new QWidget(this);
    auto *content = new QWidget(view);
    content->setObjectName(QStringLiteral("ddScrollContent"));
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 12, 12, 8);
    layout->setSpacing(8);

    // --- Agent detection tiles (M12/M33 model): dd / otel / other.
    m_insTileAgents = new QLabel(QStringLiteral("--"), view);
    m_insTileAgents->setObjectName(QStringLiteral("ddInsTileAgents"));
    m_insTileDd = new QLabel(QStringLiteral("--"), view);
    m_insTileDd->setObjectName(QStringLiteral("ddInsTileDd"));
    m_insTileOtel = new QLabel(QStringLiteral("--"), view);
    m_insTileOtel->setObjectName(QStringLiteral("ddInsTileOtel"));
    m_insTileOther = new QLabel(QStringLiteral("--"), view);
    m_insTileOther->setObjectName(QStringLiteral("ddInsTileOther"));

    auto *tiles = new QHBoxLayout();
    tiles->setSpacing(10);
    tiles->addWidget(makeTile(QStringLiteral("AGENTS"), m_insTileAgents,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("DATADOG"), m_insTileDd,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("OTEL"), m_insTileOtel,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("OTHER"), m_insTileOther,
                              nullptr, view), 1);
    layout->addLayout(tiles);

    m_instrumentation = new QLabel(QStringLiteral("--"), view);
    m_instrumentation->setObjectName(QStringLiteral("ddInstrumentation"));
    m_instrumentation->setFont(monoFont(11));

    layout->addWidget(makeBanner(QStringLiteral("INSTRUMENTATION"),
        ui_theme::accent(), view));
    layout->addWidget(
        makeCard(QStringLiteral("INSTRUMENTATION (focused app)"),
                 m_instrumentation, view), 1);

    m_instrumentation->setMinimumWidth(1);

    auto *scroll = new QScrollArea(view);
    scroll->setObjectName(QStringLiteral("ddScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setWidget(content);
    content->setAttribute(Qt::WA_StyledBackground, true);
    auto *outer = new QVBoxLayout(view);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(scroll);
    return view;
}

QWidget *DashboardPanel::buildDatabasesView() {
    auto *view = new QWidget(this);
    auto *content = new QWidget(view);
    content->setObjectName(QStringLiteral("ddScrollContent"));
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 12, 12, 8);
    layout->setSpacing(8);

    // --- Postgres-health tiles (M30/M40 model).
    m_dbTileCache = new QLabel(QStringLiteral("--"), view);
    m_dbTileCache->setObjectName(QStringLiteral("ddDbTileCache"));
    m_dbTileCommits = new QLabel(QStringLiteral("--"), view);
    m_dbTileCommits->setObjectName(QStringLiteral("ddDbTileCommits"));
    m_dbTileRollbacks = new QLabel(QStringLiteral("--"), view);
    m_dbTileRollbacks->setObjectName(QStringLiteral("ddDbTileRollbacks"));
    m_dbTileDeadlocks = new QLabel(QStringLiteral("--"), view);
    m_dbTileDeadlocks->setObjectName(QStringLiteral("ddDbTileDeadlocks"));

    auto *tiles = new QHBoxLayout();
    tiles->setSpacing(10);
    tiles->addWidget(makeTile(QStringLiteral("CACHE HIT"), m_dbTileCache,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("COMMITS /S"), m_dbTileCommits,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("ROLLBACKS"), m_dbTileRollbacks,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("DEADLOCKS"), m_dbTileDeadlocks,
                              nullptr, view), 1);
    layout->addLayout(tiles);

    m_dbmSummary = new QLabel(QStringLiteral("--"), view);
    m_dbmSummary->setObjectName(QStringLiteral("ddDbmSummary"));
    m_dbmSummary->setFont(monoFont(13, true));

    m_dbm = new QLabel(QStringLiteral("--"), view);
    m_dbm->setObjectName(QStringLiteral("ddDbm"));
    m_dbm->setFont(monoFont(10));
    m_dbm->setWordWrap(false);

    m_dbmStatements = new QLabel(QStringLiteral("--"), view);
    m_dbmStatements->setObjectName(QStringLiteral("ddDbmStatements"));
    m_dbmStatements->setFont(monoFont(10));
    m_dbmStatements->setWordWrap(false);

    m_databases = new QLabel(QStringLiteral("--"), view);
    m_databases->setObjectName(QStringLiteral("ddDatabases"));
    m_databases->setFont(monoFont(10));
    m_databases->setWordWrap(false);

    layout->addWidget(makeBanner(QStringLiteral("DATABASE MONITORING"),
        ui_theme::accent(), view));
    layout->addWidget(
        makeCard(QStringLiteral("DATABASE MONITORING (PostgreSQL)"),
                 m_dbmSummary, view));
    layout->addWidget(makeCard(QStringLiteral("DBM"), m_dbm, view), 1);

    // --- Transaction-rate history; series names are the shipped
    // postgres integration's (agent-bundle metadata on record).
    m_chartDb = new TimeseriesChart(view);
    m_chartDb->setUnit(QStringLiteral("Per Second"));
    m_chartDb->setSeriesName(QStringLiteral("postgresql.commits"));
    m_chartDb->setSeriesNameB(QStringLiteral("postgresql.rollbacks"));

    layout->addWidget(makeBanner(QStringLiteral("TRANSACTION THROUGHPUT"),
        ui_theme::banner(), view));
    layout->addWidget(makeChartCard(QStringLiteral("commits vs rollbacks"),
                                    m_chartDb, view));

    layout->addWidget(makeBanner(QStringLiteral("TOP QUERIES"),
        ui_theme::warn(), view));
    layout->addWidget(
        makeCard(QStringLiteral("TOP QUERIES (pg_stat_statements)"),
                 m_dbmStatements, view), 1);
    layout->addWidget(
        makeCard(QStringLiteral("APP DATABASE CONNECTIONS"), m_databases, view),
        1);

    m_dbm->setMinimumWidth(1);
    m_dbmStatements->setMinimumWidth(1);
    m_databases->setMinimumWidth(1);

    auto *scroll = new QScrollArea(view);
    scroll->setObjectName(QStringLiteral("ddScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setWidget(content);
    content->setAttribute(Qt::WA_StyledBackground, true);
    auto *outer = new QVBoxLayout(view);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(scroll);
    return view;
}

QWidget *DashboardPanel::buildLogsView() {
    auto *view = new QWidget(this);
    auto *content = new QWidget(view);
    content->setObjectName(QStringLiteral("ddScrollContent"));
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 12, 12, 8);
    layout->setSpacing(8);

    // --- Journal-flow tiles (per-window counts from the sample).
    m_logTileEntries = new QLabel(QStringLiteral("--"), view);
    m_logTileEntries->setObjectName(QStringLiteral("ddLogTileEntries"));
    m_logTileErrors = new QLabel(QStringLiteral("--"), view);
    m_logTileErrors->setObjectName(QStringLiteral("ddLogTileErrors"));
    m_logTileLevels = new QLabel(QStringLiteral("--"), view);
    m_logTileLevels->setObjectName(QStringLiteral("ddLogTileLevels"));
    m_logTilePipeline = new QLabel(QStringLiteral("--"), view);
    m_logTilePipeline->setObjectName(QStringLiteral("ddLogTilePipeline"));

    auto *tiles = new QHBoxLayout();
    tiles->setSpacing(10);
    tiles->addWidget(makeTile(QStringLiteral("LOG LINES"), m_logTileEntries,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("ERRORS"), m_logTileErrors,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("LEVELS"), m_logTileLevels,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("PARSE"), m_logTilePipeline,
                              nullptr, view), 1);
    layout->addLayout(tiles);

    m_logsSummary = new QLabel(QStringLiteral("--"), view);
    m_logsSummary->setObjectName(QStringLiteral("ddLogsSummary"));
    m_logsSummary->setFont(monoFont(12, true));

    layout->addWidget(makeBanner(QStringLiteral("JOURNAL"),
        ui_theme::accent(), view));
    layout->addWidget(
        makeCard(QStringLiteral("JOURNALD"), m_logsSummary, view));

    layout->addWidget(makeBanner(QStringLiteral("LOG PIPELINE"),
        ui_theme::warn(), view));

    m_logPipeline = new QLabel(QStringLiteral("--"), view);
    m_logPipeline->setObjectName(QStringLiteral("ddLogPipeline"));
    m_logPipeline->setFont(monoFont(10));
    m_logPipeline->setWordWrap(false);
    layout->addWidget(
        makeCard(QStringLiteral("LOG PIPELINE (parsed fields)"), m_logPipeline,
                 view));

    // --- Per-tick line volume (Crowsnest-own counter).
    m_chartLog = new TimeseriesChart(view);
    m_chartLog->setUnit(QStringLiteral("Count"));
    m_chartLog->setSeriesName(QStringLiteral("crowsnest.journal.lines"));
    m_chartLog->setIntegerAxis(true);

    layout->addWidget(makeBanner(QStringLiteral("LOG VOLUME"),
        ui_theme::banner(), view));
    layout->addWidget(makeChartCard(QStringLiteral("lines per journal sample"),
                                    m_chartLog, view));

    auto *sensBox = new QWidget(view);
    auto *sensLayout = new QVBoxLayout(sensBox);
    sensLayout->setContentsMargins(0, 0, 0, 0);
    sensLayout->setSpacing(4);
    m_sensitiveSummary = new QLabel(QStringLiteral("--"), sensBox);
    m_sensitiveSummary->setObjectName(QStringLiteral("ddSensitiveSummary"));
    m_sensitiveSummary->setFont(monoFont(11, true));
    m_sensitive = new QLabel(QStringLiteral("--"), sensBox);
    m_sensitive->setObjectName(QStringLiteral("ddSensitive"));
    m_sensitive->setFont(monoFont(10));
    m_sensitive->setWordWrap(false);
    sensLayout->addWidget(m_sensitiveSummary);
    sensLayout->addWidget(m_sensitive);
    layout->addWidget(
        makeCard(QStringLiteral("SENSITIVE DATA"), sensBox, view));

    m_logs = new QLabel(QStringLiteral("--"), view);
    m_logs->setObjectName(QStringLiteral("ddLogs"));
    m_logs->setFont(monoFont(10));
    m_logs->setWordWrap(false);
    layout->addWidget(makeCard(QStringLiteral("RECENT LOGS"), m_logs, view), 1);

    // Every other page wraps its content in a scroll area; this one returned
    // the bare page, so the content widget was never managed by a layout. It
    // then sized itself to its own size hint - a narrow column pinned to the
    // top-left, with the tiles squeezed until their values clipped - and the
    // narrower the text (a failed journalctl leaves one short line), the worse
    // it looked.
    auto *scroll = new QScrollArea(view);
    scroll->setObjectName(QStringLiteral("ddScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setWidget(content);
    content->setAttribute(Qt::WA_StyledBackground, true);
    auto *outer = new QVBoxLayout(view);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(scroll);
    return view;
}

QWidget *DashboardPanel::buildErrorsView() {
    auto *view = new QWidget(this);
    auto *content = new QWidget(view);
    content->setObjectName(QStringLiteral("ddScrollContent"));
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 12, 12, 8);
    layout->setSpacing(8);

    // --- Error-group tiles.
    m_errTileGroups = new QLabel(QStringLiteral("--"), view);
    m_errTileGroups->setObjectName(QStringLiteral("ddErrTileGroups"));
    m_errTileCount = new QLabel(QStringLiteral("--"), view);
    m_errTileCount->setObjectName(QStringLiteral("ddErrTileCount"));
    m_errTileWorst = new QLabel(QStringLiteral("--"), view);
    m_errTileWorst->setObjectName(QStringLiteral("ddErrTileWorst"));
    m_errTileRate = new QLabel(QStringLiteral("--"), view);
    m_errTileRate->setObjectName(QStringLiteral("ddErrTileRate"));

    auto *tiles = new QHBoxLayout();
    tiles->setSpacing(10);
    tiles->addWidget(makeTile(QStringLiteral("GROUPS"), m_errTileGroups,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("ERRORS"), m_errTileCount,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("TOP GROUP"), m_errTileWorst,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("WORST PRI"), m_errTileRate,
                              nullptr, view), 1);
    layout->addLayout(tiles);

    m_errors = new QLabel(QStringLiteral("--"), view);
    m_errors->setObjectName(QStringLiteral("ddErrors"));
    m_errors->setFont(monoFont(10));
    m_errors->setWordWrap(false);

    layout->addWidget(makeBanner(QStringLiteral("ERRORS AND WORSE"),
        ui_theme::accent(), view));
    layout->addWidget(
        makeCard(QStringLiteral("ERROR GROUPS"), m_errors, view), 1);

    m_errors->setMinimumWidth(1);

    auto *scroll = new QScrollArea(view);
    scroll->setObjectName(QStringLiteral("ddScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setWidget(content);
    content->setAttribute(Qt::WA_StyledBackground, true);
    auto *outer = new QVBoxLayout(view);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(scroll);
    return view;
}

// configureAccentDialog is the one place the accent picker's window contract is
// stated, because getting it wrong closes the process.
//
// The HUD is a frameless Qt::Tool window kept above everything, so a dialog
// parented to it renders BEHIND it and a dialog that inherits the tool level
// stays under the window it was opened from. A parentless dialog asking for
// WindowStaysOnTopHint is the shape that lands in front (M0.10.0 report: the
// file picker parented to the HUD rendered behind it and froze the console).
//
// The other half is ownership of the process's lifetime. A tool window does not
// count as a window for QApplication::quitOnLastWindowClosed, and this dialog
// does - so opening it made it the only window, and closing it quit Crowsnest.
// That is the reported bug: pick a colour, press OK, the HUD disappears and the
// colour was never applied (the run ended before the accepted colour reached
// the stylesheet). WA_QuitOnClose keeps the dialog from owning the exit.
void DashboardPanel::configureAccentDialog(QColorDialog &dialog) {
    dialog.setOption(QColorDialog::DontUseNativeDialog, true);
    dialog.setOption(QColorDialog::ShowAlphaChannel, false);
    dialog.setWindowTitle(QStringLiteral("Accent colour"));
    dialog.setWindowFlag(Qt::WindowStaysOnTopHint, true);
    dialog.setAttribute(Qt::WA_QuitOnClose, false);
    dialog.setAttribute(Qt::WA_DeleteOnClose, false);
}

// settingsRowHtml is one key/value row for a settings card whose values wrap.
// A two-column table keeps the key column fixed and wraps the value under
// itself; a padded label cannot, because Qt rich text has no hanging indent
// (M81: `text-indent` is parsed and ignored by QTextLayout).
static QString settingsRowHtml(const QString &key, const QString &value) {
    QString escaped = value;
    escaped.replace(QLatin1Char('&'), QStringLiteral("&amp;"));
    escaped.replace(QLatin1Char('<'), QStringLiteral("&lt;"));
    return QStringLiteral(
               "<tr><td style=\"padding-right:14px; vertical-align:top; "
               "white-space:nowrap;\"><span style=\"color:%1\">%2</span></td>"
               "<td><span style=\"color:%3\">%4</span></td></tr>")
        .arg(ui_theme::dim(), key, ui_theme::muted(), escaped);
}

QWidget *DashboardPanel::buildSettingsView() {
    auto *view = new QWidget(this);
    auto *content = new QWidget(view);
    content->setObjectName(QStringLiteral("ddScrollContent"));
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(10);

    // --- Configuration tiles: the shell facts in Datadog agent-status
    // terms (version / refresh cadence / monitor rules / live silences).
    m_settingsTileVersion = new QLabel(QStringLiteral("--"), view);
    m_settingsTileVersion->setObjectName(
        QStringLiteral("ddSettingsTileVersion"));
    m_settingsTileRefresh = new QLabel(QStringLiteral("--"), view);
    m_settingsTileRefresh->setObjectName(
        QStringLiteral("ddSettingsTileRefresh"));
    m_settingsTileMonitors = new QLabel(QStringLiteral("--"), view);
    m_settingsTileMonitors->setObjectName(
        QStringLiteral("ddSettingsTileMonitors"));
    m_settingsTileSilenced = new QLabel(QStringLiteral("--"), view);
    m_settingsTileSilenced->setObjectName(
        QStringLiteral("ddSettingsTileSilenced"));

    auto *tiles = new QHBoxLayout();
    tiles->setSpacing(10);
    tiles->addWidget(makeTile(QStringLiteral("VERSION"),
                              m_settingsTileVersion, nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("REFRESH"),
                              m_settingsTileRefresh, nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("MONITORS"),
                              m_settingsTileMonitors, nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("SILENCED"),
                              m_settingsTileSilenced, nullptr, view), 1);
    layout->addLayout(tiles);

    // Settings is six unrelated jobs in one page: what the app looks like, what
    // it collects, what it alerts on, what it sends, and how to diagnose it.
    // Stacked vertically they read as one long wall of text, so they are a
    // sub-nav now: one section visible at a time, the summary tiles always on
    // top. No banner is needed per section - the nav item already says it.
    auto *settingsNav = new QListWidget(content);
    settingsNav->setObjectName(QStringLiteral("ddSettingsNav"));
    settingsNav->setFixedWidth(132);
    settingsNav->setFocusPolicy(Qt::NoFocus);
    settingsNav->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *settingsPages = new QStackedWidget(content);
    settingsPages->setObjectName(QStringLiteral("ddSettingsPages"));
    // The stack is exactly as wide as the space it is given. Without this its
    // size hint is the widest page (the diagnostics card's long command lines),
    // so every section was laid out wider than the viewport and the disclosure
    // card was clipped at the right edge.
    settingsPages->setMinimumWidth(1);
    settingsPages->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);

    auto addSettingsPage = [&](const QString &name) {
        auto *page = new QWidget(settingsPages);
        auto *pageLayout = new QVBoxLayout(page);
        pageLayout->setContentsMargins(0, 0, 0, 0);
        pageLayout->setSpacing(10);
        settingsNav->addItem(name);
        settingsPages->addWidget(page);
        return pageLayout;
    };
    QVBoxLayout *appearancePage = addSettingsPage(QStringLiteral("Appearance"));
    QVBoxLayout *collectionPage = addSettingsPage(QStringLiteral("Collection"));
    QVBoxLayout *alertsPage = addSettingsPage(QStringLiteral("Alerts"));
    QVBoxLayout *remotePage = addSettingsPage(QStringLiteral("Remote"));
    QVBoxLayout *aboutPage = addSettingsPage(QStringLiteral("About"));
    connect(settingsNav, &QListWidget::currentRowChanged, settingsPages,
            &QStackedWidget::setCurrentIndex);
    settingsNav->setCurrentRow(0);

    auto *settingsSplit = new QHBoxLayout;
    settingsSplit->setSpacing(12);
    settingsSplit->addWidget(settingsNav);
    settingsSplit->addWidget(settingsPages, 1);
    layout->addLayout(settingsSplit, 1);

    // --- Software + runtime identity (agent "Host Info" block analog).
    m_settingsSoftware = new QLabel(QStringLiteral("--"), view);
    m_settingsSoftware->setObjectName(QStringLiteral("ddSettingsInfo"));
    m_settingsSoftware->setFont(monoFont(10));
    m_settingsSoftware->setTextFormat(Qt::RichText);
    // Settings values (paths, endpoints, verb lines) are the point of the
    // page, so they wrap instead of clipping past the card edge.
    m_settingsSoftware->setWordWrap(true);

    aboutPage->addWidget(makeCard(QStringLiteral("SOFTWARE"),
                                  m_settingsSoftware, view));

    // --- Collection settings (agent config-group analog: what is collected
    // and how often, plus the local-only scope guarantee).
    m_settingsGeneral = new QLabel(QStringLiteral("--"), view);
    m_settingsGeneral->setObjectName(QStringLiteral("ddSettingsInfo"));
    m_settingsGeneral->setFont(monoFont(10));
    m_settingsGeneral->setTextFormat(Qt::RichText);
    m_settingsGeneral->setWordWrap(true);

    m_settingsScope = new QLabel(QStringLiteral("--"), view);
    m_settingsScope->setObjectName(QStringLiteral("ddSettingsScope"));
    m_settingsScope->setFont(monoFont(10));
    m_settingsScope->setTextFormat(Qt::RichText);
    m_settingsScope->setWordWrap(true);

    collectionPage->addWidget(makeCard(QStringLiteral("GENERAL"),
                                       m_settingsGeneral, view));

    // Identity: one name and this machine's labels. The labels are authored
    // text everywhere else in the config; this is the one place a person can
    // set them without knowing the file format. The save path validates with
    // the same rules the fleet parser uses, so the UI cannot write a line the
    // reader would refuse.
    auto *identityCard = new QWidget(view);
    auto *identityLayout = new QVBoxLayout(identityCard);
    identityLayout->setContentsMargins(0, 0, 0, 0);
    identityLayout->setSpacing(6);
    auto *nameCaption = new QLabel(QStringLiteral("machine name"), identityCard);
    nameCaption->setObjectName(QStringLiteral("ddSettingsLabel"));
    nameCaption->setFont(monoFont(9));
    m_identityName = new QLineEdit(identityCard);
    m_identityName->setObjectName(QStringLiteral("ddIdentityName"));
    m_identityName->setPlaceholderText(QStringLiteral("hostname"));
    m_identityName->setFont(monoFont(10));
    auto *labelsCaption =
        new QLabel(QStringLiteral("labels"), identityCard);
    labelsCaption->setObjectName(QStringLiteral("ddSettingsLabel"));
    labelsCaption->setFont(monoFont(9));
    m_identityLabels = new QLineEdit(identityCard);
    m_identityLabels->setObjectName(QStringLiteral("ddIdentityLabels"));
    m_identityLabels->setPlaceholderText(
        QStringLiteral("role=web env=prod team=payments"));
    m_identityLabels->setFont(monoFont(10));
    auto *identityHint = new QLabel(
        QStringLiteral("one line of key=value pairs (up to 8). Used on the "
                       "Fleet page, as the relay's name for this machine, and "
                       "by label filters. Empty name = the hostname."),
        identityCard);
    identityHint->setObjectName(QStringLiteral("ddIdentityHint"));
    identityHint->setFont(monoFont(9));
    identityHint->setWordWrap(true);
    identityHint->setMinimumWidth(1);
    auto *identityRow = new QHBoxLayout;
    identityRow->setSpacing(8);
    auto *identitySave = new QPushButton(QStringLiteral("SAVE"), identityCard);
    identitySave->setObjectName(QStringLiteral("ddIdentitySave"));
    identitySave->setCursor(Qt::PointingHandCursor);
    identitySave->setFocusPolicy(Qt::NoFocus);
    m_identityStatus = new QLabel(identityCard);
    m_identityStatus->setObjectName(QStringLiteral("ddIdentityStatus"));
    m_identityStatus->setFont(monoFont(9));
    m_identityStatus->setWordWrap(true);
    m_identityStatus->setMinimumWidth(1);
    identityRow->addWidget(identitySave);
    identityRow->addWidget(m_identityStatus, 1);
    connect(identitySave, &QPushButton::clicked, this, [this]() {
        emit identitySaveRequested(m_identityName->text(),
                                   m_identityLabels->text());
    });
    identityLayout->addWidget(nameCaption);
    identityLayout->addWidget(m_identityName);
    identityLayout->addWidget(labelsCaption);
    identityLayout->addWidget(m_identityLabels);
    identityLayout->addWidget(identityHint);
    identityLayout->addLayout(identityRow);
    collectionPage->addWidget(makeCard(QStringLiteral("IDENTITY"),
                                       identityCard, view));

    // FIRST RUN is a one-time page; this is where it comes back.
    auto *onboardingCard = new QWidget(view);
    auto *onboardingLayout = new QHBoxLayout(onboardingCard);
    onboardingLayout->setContentsMargins(0, 0, 0, 0);
    onboardingLayout->setSpacing(8);
    auto *onboardingNote = new QLabel(
        QStringLiteral("the Integrations page opens with a six-step first-run "
                       "checklist; dismissing it is remembered"),
        onboardingCard);
    onboardingNote->setObjectName(QStringLiteral("ddOnboardingNote"));
    onboardingNote->setFont(monoFont(9));
    onboardingNote->setWordWrap(true);
    onboardingNote->setMinimumWidth(1);
    auto *showAgain =
        new QPushButton(QStringLiteral("SHOW AGAIN"), onboardingCard);
    showAgain->setObjectName(QStringLiteral("ddOnboardingShow"));
    showAgain->setCursor(Qt::PointingHandCursor);
    showAgain->setFocusPolicy(Qt::NoFocus);
    connect(showAgain, &QPushButton::clicked, this, [this]() {
        setOnboardingHidden(false);
        emit onboardingResetRequested();
    });
    onboardingLayout->addWidget(onboardingNote, 1);
    onboardingLayout->addWidget(showAgain);
    collectionPage->addWidget(makeCard(QStringLiteral("FIRST RUN"),
                                       onboardingCard, view));

    m_settingsFocus = new QLabel(QStringLiteral("focus  checking..."), view);
    m_settingsFocus->setObjectName(QStringLiteral("ddFocusStatus"));
    m_settingsFocus->setFont(monoFont(10));
    m_settingsFocus->setWordWrap(true);
    m_settingsFocus->setTextFormat(Qt::PlainText);
    m_focusSetupButton =
        new QPushButton(QStringLiteral("SET UP FOCUS BRIDGE"), view);
    m_focusSetupButton->setObjectName(QStringLiteral("ddFocusSetup"));
    m_focusSetupButton->setFocusPolicy(Qt::NoFocus);
    m_focusSetupButton->setCursor(Qt::PointingHandCursor);
    m_focusSetupButton->setVisible(false);
    connect(m_focusSetupButton, &QPushButton::clicked, this,
            &DashboardPanel::focusBridgeSetupRequested);
    auto *focusCard = new QWidget(view);
    auto *focusLayout = new QVBoxLayout(focusCard);
    focusLayout->setContentsMargins(0, 0, 0, 0);
    focusLayout->setSpacing(8);
    focusLayout->addWidget(m_settingsFocus);
    focusLayout->addWidget(m_focusSetupButton, 0, Qt::AlignLeft);
    collectionPage->addWidget(makeCard(QStringLiteral("FOCUS"), focusCard, view));
    collectionPage->addWidget(makeCard(QStringLiteral("COLLECTION SCOPE"),
                                       m_settingsScope, view));

    // M66: editable monitors — runtime threshold/cycles reconfiguration
    // grounded on shipped monit 5.34.2 strings ("Monit reloaded",
    // "reload - Reinitialize monit", "for %d cycles",
    // "The number of cycles must be between 1 and %zu", per-metric
    // "CPU usage limit"/"Memory usage limit" vocabulary): edit each
    // rule's threshold + sustained cycles, applied live and persisted.
    auto *monitorsCard = new QFrame(this);
    monitorsCard->setObjectName(QStringLiteral("ddCard"));
    auto *monLayout = new QVBoxLayout(monitorsCard);
    monLayout->setContentsMargins(14, 12, 14, 14);
    monLayout->setSpacing(8);

    struct MonitorBounds {
        const char *id;
        double min;
        double max;
        int decimals;
    };
    static const QList<MonitorBounds> monitorBounds = {
        {"app_cpu", 0.0, 100.0, 0},
        {"host_cpu", 0.0, 100.0, 0},
        {"host_mem", 0.0, 100.0, 0},
        {"disk", 0.0, 100.0, 0},
        {"services_failed", 0.0, 100.0, 0},
        {"k8s_issues", 0.0, 100.0, 0},
        {"journal_errors", 0.0, 1000.0, 0},
        {"watchdog_anomaly", 0.0, 50.0, 1},
        {"watchdog_forecast", 0.0, 120.0, 0},
        {"kernel_fd", 0.0, 100.0, 0},
        {"host_steal", 0.0, 100.0, 1},
        {"host_temp", 0.0, 150.0, 1},
        {"battery_low", 0.0, 100.0, 0},
        {"cloud_spend", 0.0, 1000000.0, 2},
        {"cloud_forecast", 0.0, 1000000.0, 2},
        {"slo_burn", 0.0, 1000.0, 1},
    };
    auto boundsFor = [](const QString &id) {
        for (const MonitorBounds &b : monitorBounds) {
            if (QLatin1String(b.id) == id) {
                return b;
            }
        }
        return MonitorBounds{nullptr, 0.0, 1000000.0, 0};
    };

    for (const AlertRule &rule : defaultAlertRules()) {
        const MonitorBounds b = boundsFor(rule.id);
        auto *row = new QHBoxLayout();
        row->setSpacing(8);

        auto *title = new QLabel(rule.title, monitorsCard);
        title->setObjectName(QStringLiteral("ddSettingsLabel"));
        title->setFont(monoFont(10));
        auto *sev = new QLabel(rule.severity.toUpper(), monitorsCard);
        sev->setFont(monoFont(9, true));
        sev->setStyleSheet(
            rule.severity == QStringLiteral("critical")
                ? QStringLiteral("color: %1;").arg(ui_theme::crit())
                : QStringLiteral("color: %1;").arg(ui_theme::warn()));

        auto *threshold = new QDoubleSpinBox(monitorsCard);
        // Named so a test can assert the per-rule bounds the editor carries.
        threshold->setObjectName(QStringLiteral("ddMonitorSpin_") + rule.id);
        threshold->setRange(b.min, b.max);
        threshold->setDecimals(b.decimals);
        threshold->setFixedWidth(96);
        threshold->setAlignment(Qt::AlignRight);
        auto *cycleSpin = new QSpinBox(monitorsCard);
        cycleSpin->setRange(1, 100);
        cycleSpin->setFixedWidth(96);
        cycleSpin->setAlignment(Qt::AlignRight);

        auto emitRow = [this, threshold, cycleSpin, rule]() {
            AlertRule updated = rule;
            updated.threshold = threshold->value();
            updated.sustained = cycleSpin->value();
            emit monitorChanged(updated);
        };
        connect(threshold, &QDoubleSpinBox::valueChanged, this, emitRow);
        connect(cycleSpin, &QSpinBox::valueChanged, this, emitRow);

        const auto oldThreshold = m_monitorThreshold.take(rule.id);
        if (oldThreshold != nullptr) {
            delete oldThreshold;
        }
        const auto oldCycles = m_monitorCycles.take(rule.id);
        if (oldCycles != nullptr) {
            delete oldCycles;
        }
        m_monitorThreshold.insert(rule.id, threshold);
        m_monitorCycles.insert(rule.id, cycleSpin);

        auto *unitLabel = new QLabel(rule.unit, monitorsCard);
        unitLabel->setObjectName(QStringLiteral("ddSettingsPath"));
        unitLabel->setFont(monoFont(9));

        row->addWidget(title, 1);
        row->addWidget(sev);
        row->addWidget(threshold);
        row->addWidget(unitLabel);
        row->addWidget(cycleSpin);
        auto *cyclesLabel = new QLabel(QStringLiteral("cycles"), monitorsCard);
        cyclesLabel->setObjectName(QStringLiteral("ddSettingsPath"));
        cyclesLabel->setFont(monoFont(9));
        row->addWidget(cyclesLabel);
        monLayout->addLayout(row);
    }

    auto *resetRow = new QHBoxLayout();
    resetRow->addStretch(1);
    auto *monitorReset = new QPushButton(QStringLiteral("RESET"), monitorsCard);
    monitorReset->setObjectName(QStringLiteral("ddCopy"));
    monitorReset->setCursor(Qt::PointingHandCursor);
    monitorReset->setFocusPolicy(Qt::NoFocus);
    monitorReset->setToolTip(
        QStringLiteral("restore the built-in monitor defaults"));
    connect(monitorReset, &QPushButton::clicked, this,
            &DashboardPanel::monitorsResetRequested);
    resetRow->addWidget(monitorReset);
    monLayout->addLayout(resetRow);

    alertsPage->addWidget(makeCard(QStringLiteral("alert rules"),
                                   monitorsCard, view));

    // --- M99: what the paid tier leaves this machine, field group by field
    // group. The shape is the M84 CLOUD FOOTPRINT card, because a disclosure is
    // only a disclosure if the reader can check it without leaving the app.
    m_remoteReport = new QLabel(remoteReportCardText(RemoteInfo{}), view);
    m_remoteReport->setObjectName(QStringLiteral("ddRemoteReport"));
    m_remoteReport->setFont(monoFont(9));
    m_remoteReport->setWordWrap(true);
    m_remoteReport->setMinimumWidth(1);

    // The two switches that decide what leaves this machine, then the
    // disclosure card that lists it field group by field group.
    m_settingsRemote = new QLabel(QStringLiteral("--"), view);
    m_settingsRemote->setObjectName(QStringLiteral("ddSettingsInfo"));
    m_settingsRemote->setFont(monoFont(10));
    m_settingsRemote->setTextFormat(Qt::RichText);
    m_settingsRemote->setWordWrap(true);

    auto *deliveryBox = new QWidget(view);
    auto *deliveryLayout = new QVBoxLayout(deliveryBox);
    deliveryLayout->setContentsMargins(0, 0, 0, 0);
    deliveryLayout->setSpacing(8);
    deliveryLayout->addWidget(m_settingsRemote);
    auto *webhookTest = new QPushButton(QStringLiteral("SEND TEST"), deliveryBox);
    webhookTest->setObjectName(QStringLiteral("ddWebhookTest"));
    webhookTest->setCursor(Qt::PointingHandCursor);
    webhookTest->setFocusPolicy(Qt::NoFocus);
    webhookTest->setToolTip(
        QStringLiteral("send one synthetic alert to the configured receiver"));
    connect(webhookTest, &QPushButton::clicked, this,
            &DashboardPanel::webhookTestRequested);
    auto *testRow = new QHBoxLayout;
    testRow->setContentsMargins(0, 0, 0, 0);
    testRow->addWidget(webhookTest, 0);
    testRow->addStretch(1);
    deliveryLayout->addLayout(testRow);
    remotePage->addWidget(makeCard(QStringLiteral("delivery"), deliveryBox,
                                   view));
    remotePage->addWidget(makeCard(QStringLiteral("what would leave this host"),
                                   m_remoteReport, view));

    // Diagnostics: command rows with copy buttons. Mirrors the shipped
    // Datadog agent's local surface (status/configcheck/flare per its
    // cmd/agent/subcommands and the embedded CLI strings in its binary;
    // launch-gui "starts the Datadog Agent GUI") mapped onto Crowsnest's
    // dump/probe/log/service verbs.
    auto *diagCard = new QFrame(this);
    diagCard->setObjectName(QStringLiteral("ddCard"));
    auto *diagLayout = new QVBoxLayout(diagCard);
    diagLayout->setContentsMargins(14, 12, 14, 14);
    diagLayout->setSpacing(10);

    // Two commands, because these are the two a person reaches for while
    // looking at the GUI: the snapshot they can paste into a report, and the log
    // tail. `--probe`, `--record`, `status`, `stop` and `restart` are the
    // service verbs and the docs; a settings page is not a manual.
    const QList<QPair<QString, QString>> commands = {
        {QStringLiteral("machine snapshot (JSON)"),
         QStringLiteral("crowsnest --dump")},
        {QStringLiteral("tail the HUD log"),
         QStringLiteral("crowsnest logs")},
    };
    for (const auto &pair : commands) {
        auto *row = new QHBoxLayout();
        row->setSpacing(8);
        auto *what = new QLabel(pair.first, diagCard);
        what->setObjectName(QStringLiteral("ddSettingsLabel"));
        what->setFont(monoFont(10));
        auto *cmd = new QLabel(pair.second, diagCard);
        cmd->setObjectName(QStringLiteral("ddSettingsPath"));
        cmd->setFont(monoFont(9));
        cmd->setWordWrap(false);
        cmd->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        auto *copy = new QPushButton(QStringLiteral("COPY"), diagCard);
        copy->setObjectName(QStringLiteral("ddCopy"));
        copy->setCursor(Qt::PointingHandCursor);
        copy->setFocusPolicy(Qt::NoFocus);
        copy->setToolTip(QStringLiteral("copy '%1'").arg(pair.second));
        copy->setProperty("command", pair.second);
        connect(copy, &QPushButton::clicked, this,
                &DashboardPanel::copySettingCommand);
        row->addWidget(what, 1);
        row->addWidget(cmd);
        row->addWidget(copy);
        diagLayout->addLayout(row);
    }
    auto *exportRow = new QHBoxLayout();
    exportRow->setSpacing(8);
    auto *exportWhat = new QLabel(
        QStringLiteral("export this session's history"), diagCard);
    exportWhat->setObjectName(QStringLiteral("ddSettingsLabel"));
    exportWhat->setFont(monoFont(10));
    auto *exportCsv = new QPushButton(QStringLiteral("EXPORT CSV"), diagCard);
    exportCsv->setObjectName(QStringLiteral("ddCopy"));
    exportCsv->setCursor(Qt::PointingHandCursor);
    exportCsv->setFocusPolicy(Qt::NoFocus);
    exportCsv->setToolTip(
        QStringLiteral("write the sampled history to a CSV file"));
    connect(exportCsv, &QPushButton::clicked, this, [this]() {
        emit historyExportRequested(QStringLiteral("csv"));
    });
    auto *exportJson = new QPushButton(QStringLiteral("EXPORT JSON"), diagCard);
    exportJson->setObjectName(QStringLiteral("ddCopy"));
    exportJson->setCursor(Qt::PointingHandCursor);
    exportJson->setFocusPolicy(Qt::NoFocus);
    exportJson->setToolTip(
        QStringLiteral("write the sampled history to a JSON file"));
    connect(exportJson, &QPushButton::clicked, this, [this]() {
        emit historyExportRequested(QStringLiteral("json"));
    });
    exportRow->addWidget(exportWhat, 1);
    exportRow->addWidget(exportCsv);
    exportRow->addWidget(exportJson);
    diagLayout->addLayout(exportRow);

    auto *reportRow = new QHBoxLayout();
    reportRow->setSpacing(8);
    auto *reportWhat = new QLabel(
        QStringLiteral("copy the diagnostic report"), diagCard);
    reportWhat->setToolTip(QStringLiteral(
        "version, paths, collection settings and monitor counts - the analog "
        "of the agent's flare bundle"));
    reportWhat->setObjectName(QStringLiteral("ddSettingsLabel"));
    reportWhat->setFont(monoFont(10));
    auto *copyReport = new QPushButton(QStringLiteral("COPY REPORT"), diagCard);
    copyReport->setObjectName(QStringLiteral("ddCopy"));
    copyReport->setCursor(Qt::PointingHandCursor);
    copyReport->setFocusPolicy(Qt::NoFocus);
    copyReport->setToolTip(QStringLiteral(
        "copy version, paths, collection settings and monitor counts"));
    connect(copyReport, &QPushButton::clicked, this,
            &DashboardPanel::copyDiagnosticsReport);
    reportRow->addWidget(reportWhat, 1);
    reportRow->addWidget(copyReport);
    diagLayout->addLayout(reportRow);

    // --- APPEARANCE -------------------------------------------------------
    // Two decisions and nothing else: one chrome colour, and one backdrop from
    // a curated set. There is no "pick any image" here on purpose - the one
    // attempt at that ended with the PID and CPU readout camouflaged into a
    // photograph, which is a correctness bug wearing a style hat.
    auto *appearanceCard = new QWidget(view);
    auto *appLayout = new QVBoxLayout(appearanceCard);
    appLayout->setContentsMargins(0, 0, 0, 0);
    appLayout->setSpacing(12);

    // --- accent: presets on the left, the exact value and a picker on the
    // right, so the row reads as "choose" and "fine tune".
    auto *accentRow = new QHBoxLayout;
    accentRow->setSpacing(6);
    auto *accentCaption = new QLabel(QStringLiteral("accent"), appearanceCard);
    accentCaption->setFont(monoFont(9));
    accentCaption->setObjectName(QStringLiteral("ddSettingsLabel"));
    accentCaption->setMinimumWidth(70);
    accentRow->addWidget(accentCaption);
    auto *accentGroup = new QButtonGroup(appearanceCard);
    accentGroup->setExclusive(true);
    for (const QPair<QString, QString> &preset : ui_theme::accentPresets()) {
        auto *button = new QPushButton(preset.first, appearanceCard);
        button->setObjectName(QStringLiteral("ddPresetBtn"));
        button->setFont(monoFont(9));
        button->setCheckable(true);
        button->setCursor(Qt::PointingHandCursor);
        button->setFocusPolicy(Qt::NoFocus);
        button->setToolTip(preset.second);
        if (preset.second == m_accentHex) {
            button->setChecked(true);
        }
        accentGroup->addButton(button);
        const QString hex = preset.second;
        connect(button, &QPushButton::clicked, this, [this, hex, button]() {
            m_accentHex = hex;
            if (m_accentSwatch != nullptr) {
                m_accentSwatch->setText(hex);
                m_accentSwatch->setStyleSheet(
                    QStringLiteral("color: %1;").arg(hex));
            }
            Q_UNUSED(button);
            emit appearanceChanged(accentHex(), accentOpacity(), wallpaperId());
        });
        accentRow->addWidget(button);
    }
    accentRow->addSpacing(8);
    m_accentSwatch = new QLabel(m_accentHex, appearanceCard);
    m_accentSwatch->setObjectName(QStringLiteral("ddAccentSwatch"));
    m_accentSwatch->setFont(monoFont(10));
    m_accentSwatch->setStyleSheet(
        QStringLiteral("color: %1;").arg(m_accentHex));
    accentRow->addWidget(m_accentSwatch);
    auto *accentPick = new QPushButton(QStringLiteral("PICK"), appearanceCard);
    accentPick->setObjectName(QStringLiteral("ddPresetBtn"));
    accentPick->setFont(monoFont(9));
    accentPick->setCursor(Qt::PointingHandCursor);
    accentPick->setFocusPolicy(Qt::NoFocus);
    connect(accentPick, &QPushButton::clicked, this, [this, accentGroup]() {
        QColorDialog dialog{QColor(m_accentHex)};
        configureAccentDialog(dialog);
        if (dialog.exec() != QDialog::Accepted) {
            return;
        }
        m_accentHex = dialog.selectedColor().name(QColor::HexRgb);
        if (m_accentSwatch != nullptr) {
            m_accentSwatch->setText(m_accentHex);
            m_accentSwatch->setStyleSheet(
                QStringLiteral("color: %1;").arg(m_accentHex));
        }
        // A hand-picked colour is not one of the presets, and leaving the last
        // preset checked would claim it was.
        if (accentGroup != nullptr) {
            accentGroup->setExclusive(false);
            for (QAbstractButton *button : accentGroup->buttons()) {
                button->setChecked(false);
            }
            accentGroup->setExclusive(true);
        }
        emit appearanceChanged(accentHex(), accentOpacity(), wallpaperId());
    });
    accentRow->addWidget(accentPick);
    accentRow->addStretch(1);
    appLayout->addLayout(accentRow);

    // --- wallpaper: a swatch grid drawn by the same painter the HUD uses, so
    // a preview cannot promise a look the window does not deliver.
    auto *swatchRow = new QHBoxLayout;
    swatchRow->setSpacing(8);
    auto *wallCaption = new QLabel(
        QStringLiteral("backdrop"), appearanceCard);
    wallCaption->setFont(monoFont(9));
    wallCaption->setObjectName(QStringLiteral("ddSettingsLabel"));
    wallCaption->setMinimumWidth(70);
    wallCaption->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    swatchRow->addWidget(wallCaption);
    auto *swatches = new QHBoxLayout;
    swatches->setSpacing(8);
    m_wallpaperGroup = new QButtonGroup(appearanceCard);
    m_wallpaperGroup->setExclusive(true);
    for (const WallpaperPreset &preset : wallpaperPresets()) {
        auto *tile = new QToolButton(appearanceCard);
        tile->setObjectName(QStringLiteral("ddSwatch"));
        tile->setCheckable(true);
        tile->setChecked(preset.id == m_wallpaper);
        tile->setCursor(Qt::PointingHandCursor);
        tile->setFocusPolicy(Qt::NoFocus);
        tile->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        tile->setIcon(QIcon(wallpaperPreview(preset.id, QSize(72, 34))));
        tile->setIconSize(QSize(72, 34));
        tile->setText(preset.name);
        tile->setFont(monoFont(9));
        tile->setMinimumWidth(84);
        m_wallpaperGroup->addButton(tile);
        const QString id = preset.id;
        connect(tile, &QToolButton::clicked, this, [this, id]() {
            m_wallpaper = id;
            emit appearanceChanged(accentHex(), accentOpacity(), wallpaperId());
        });
        swatches->addWidget(tile);
    }
    swatches->addStretch(1);
    swatchRow->addLayout(swatches, 1);
    appLayout->addLayout(swatchRow);

    // --- collapsed opacity: a slider, because "how see-through" is a feel,
    // not a number you type. The strip only; MORE is always fully solid.
    auto *opacityRow = new QHBoxLayout;
    opacityRow->setSpacing(10);
    auto *opacityCaption = new QLabel(
        QStringLiteral("strip opacity"), appearanceCard);
    opacityCaption->setFont(monoFont(9));
    opacityCaption->setObjectName(QStringLiteral("ddSettingsLabel"));
    opacityCaption->setMinimumWidth(70);
    opacityRow->addWidget(opacityCaption);
    m_opacitySlider = new QSlider(Qt::Horizontal, appearanceCard);
    m_opacitySlider->setObjectName(QStringLiteral("ddOpacitySlider"));
    m_opacitySlider->setRange(40, 100);
    m_opacitySlider->setSingleStep(5);
    m_opacitySlider->setPageStep(10);
    m_opacitySlider->setValue(m_opacityPercent);
    m_opacitySlider->setFixedWidth(180);
    m_opacitySlider->setFocusPolicy(Qt::ClickFocus);
    m_opacityValue = new QLabel(QStringLiteral("%1%").arg(m_opacityPercent),
                                appearanceCard);
    m_opacityValue->setObjectName(QStringLiteral("ddOpacityValue"));
    m_opacityValue->setFont(monoFont(10));
    m_opacityValue->setMinimumWidth(36);
    connect(m_opacitySlider, &QSlider::valueChanged, this, [this](int value) {
        m_opacityPercent = value;
        if (m_opacityValue != nullptr) {
            m_opacityValue->setText(QStringLiteral("%1%").arg(value));
        }
        emit opacityChanged(value);
    });
    opacityRow->addWidget(m_opacitySlider);
    opacityRow->addWidget(m_opacityValue);
    // No explanatory label here: the slider already says what it is, and the
    // sentence that used to sit at the end of the row ("collapsed HUD only -
    // MORE is always fully solid") pushed the row past the card and clipped
    // its own caption. It is the slider's tooltip now.
    m_opacitySlider->setToolTip(QStringLiteral(
        "opacity of the collapsed strip - MORE is always fully solid"));
    opacityRow->addStretch(1);
    appLayout->addLayout(opacityRow);

    appearancePage->addWidget(
        makeCard(QStringLiteral("accent, backdrop, strip opacity"),
                 appearanceCard, view));

    aboutPage->addWidget(diagCard);
    aboutPage->addStretch(1);
    appearancePage->addStretch(1);
    collectionPage->addStretch(1);
    alertsPage->addStretch(1);
    remotePage->addStretch(1);

    // Fit the viewport width: width-only clamps (heights stay natural).
    m_settingsSoftware->setMinimumWidth(1);
    m_settingsGeneral->setMinimumWidth(1);
    m_settingsScope->setMinimumWidth(1);
    m_settingsRemote->setMinimumWidth(1);

    auto *scroll = new QScrollArea(view);
    scroll->setObjectName(QStringLiteral("ddScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setWidget(content);
    content->setAttribute(Qt::WA_StyledBackground, true);
    auto *outer = new QVBoxLayout(view);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(scroll);

    applySettingsInfo();
    return view;
}

void DashboardPanel::applySettingsInfo() {
    if (m_settingsSoftware == nullptr) {
        return;
    }
    // Seed the identity editors from the config once. A field the user is
    // typing in is left alone: a tick must not reset the cursor mid-word.
    if (m_settings.onboardingHidden) {
        setOnboardingHidden(true);
    }
    if (!m_boardSeeded && !m_settings.boardWidgets.isEmpty()) {
        m_boardSeeded = true;
        applyBoard(m_settings.boardWidgets);
    }
    if (m_identityName != nullptr && !m_identityName->hasFocus()
        && !m_settings.fleetName.isEmpty()) {
        m_identityName->setText(m_settings.fleetName);
    }
    if (m_identityLabels != nullptr && !m_identityLabels->hasFocus()
        && !m_settings.fleetLabels.isEmpty()) {
        m_identityLabels->setText(m_settings.fleetLabels);
    }
    auto span = [](const QString &color, const QString &text) {
        return QStringLiteral("<span style=\"color:%1;\">%2</span>")
            .arg(color, text);
    };
    auto dim = [&span](const QString &text) {
        return span(ui_theme::dim(), text);
    };
    auto muted = [&span](const QString &text) {
        return span(ui_theme::muted(), text);
    };
    auto strong = [&span](const QString &text) {
        return span(ui_theme::text(), text);
    };
    // One row per setting: &nbsp; padding lines the value column up, and
    // the hanging indent means a wrapped value continues under the value
    // column instead of running back to the card edge.
    const int valueIndent =
        QFontMetrics(m_settingsGeneral->font()).horizontalAdvance(
            QLatin1Char('M')) * 11;
    // Wrapped values break at a space and continue under the value column
    // (Qt rich text has no hanging indent, so the padding is repeated).
    auto wrapValue = [](const QString &text, int width) {
        QString clean = text;
        clean.replace(QLatin1Char('\n'), QStringLiteral(" \u00b7 "));
        QString out;
        int column = 0;
        for (int i = 0; i < clean.size(); ++i) {
            const QChar ch = clean.at(i);
            if (ch == QLatin1Char('\n')) {
                out += QStringLiteral("<br/>");
                out += QStringLiteral("&nbsp;").repeated(11);
                column = 0;
                continue;
            }
            if (column >= width && ch == QLatin1Char(' ')) {
                out += QStringLiteral("<br/>");
                out += QStringLiteral("&nbsp;").repeated(11);
                column = 0;
                continue;
            }
            out += ch;
            ++column;
        }
        return out;
    };
    auto row = [&, valueIndent](const QString &label, const QString &value) {
        QString padded = label;
        while (padded.size() < 11) {
            padded += QLatin1Char(' ');
        }
        padded.replace(QLatin1Char(' '), QStringLiteral("&nbsp;"));
        return QStringLiteral(
                   "<div style=\"margin-left:%1px; text-indent:-%1px;\">%2 %3</div>")
            .arg(valueIndent)
            .arg(dim(padded), value);
    };

    const QString version = m_settings.version.isEmpty()
        ? QStringLiteral("--")
        : m_settings.version;
    const QString platform = m_osName;
    const bool configOk = m_settings.configError.isEmpty();
    const QString configStatus =
        configOk ? span(ui_theme::ok(), QStringLiteral("ok"))
                 : span(ui_theme::crit(),
                        QStringLiteral("error: %1")
                            .arg(m_settings.configError));
    const QString configPath = m_settings.configPath.isEmpty()
        ? QStringLiteral("--")
        : m_settings.configPath;
    const QString logPath = m_settings.logPath.isEmpty()
        ? QStringLiteral("--")
        : m_settings.logPath;

    // Agent \"Host Info\" analog: the runtime identity the console is
    // reporting as, then where its config and log actually live.
    QString software;
    software += row(QStringLiteral("version"),
                    strong(version) + dim(QStringLiteral(" on ")) + strong(platform));
    software += row(QStringLiteral("config"),
                    configPath + QStringLiteral("  ") + configStatus);
    software += row(QStringLiteral("log"), logPath);
    m_settingsSoftware->setText(software);

    QString general;
    general += row(QStringLiteral("refresh"),
                   strong(QStringLiteral("%1 ms").arg(m_settings.sampleIntervalMs)));
    general += row(
        QStringLiteral("prometheus"),
        m_settings.metricsLine.isEmpty()
            ? muted(QStringLiteral("--"))
            : muted(wrapValue(m_settings.metricsLine, 88)));
    general += row(
        QStringLiteral("export"),
        m_settings.exportLine.isEmpty()
            ? muted(QStringLiteral("--"))
            : muted(wrapValue(m_settings.exportLine, 88)));
    general += row(
        QStringLiteral("history"),
        m_settings.historyLine.isEmpty()
            ? muted(QStringLiteral("--"))
            : muted(m_settings.historyLine));
    general += row(
        QStringLiteral("timeline"),
        m_settings.timelineLine.isEmpty()
            ? muted(QStringLiteral("--"))
            : muted(m_settings.timelineLine));
    general += row(
        QStringLiteral("overlay"),
        m_settings.overlayLine.isEmpty()
            ? muted(QStringLiteral("--"))
            : muted(wrapValue(m_settings.overlayLine, 88)));
    general += row(
        QStringLiteral("cloud"),
        m_settings.cloudLine.isEmpty()
            ? muted(QStringLiteral("--"))
            : muted(wrapValue(m_settings.cloudLine, 88)));
    general += row(
        QStringLiteral("self cost"),
        strong(tickbudget::selfCostText(m_liveSelf)));
    general += row(
        QStringLiteral("tick"),
        muted(wrapValue(tickbudget::tickCostText(m_liveTick), 88)));
    general += row(
        QStringLiteral("sections"),
        muted(wrapValue(tickbudget::tickSectionText(m_liveTick), 88)));
    m_settingsGeneral->setText(general);

    // Remote: the two switches that decide what leaves this machine. They live
    // on their own section because they are the paid tier's whole setup, not a
    // collection detail.
    if (m_settingsRemote != nullptr) {
        const QString remoteValue = m_settings.remoteLine.isEmpty()
            ? QStringLiteral("off - nothing leaves this machine")
            : m_settings.remoteLine;
        const QString webhookValue = m_settings.webhookLine.isEmpty()
            ? QStringLiteral("--")
            : m_settings.webhookLine;
        m_settingsRemote->setText(
            QStringLiteral("<table cellspacing=\"0\" cellpadding=\"1\">")
            + settingsRowHtml(QStringLiteral("remote"), remoteValue)
            + settingsRowHtml(QStringLiteral("webhook"), webhookValue)
            + QStringLiteral("</table>"));
    }

    // Collection scope: every surface the backend can reach on this OS.
    // Unsupported surfaces are named rather than silently missing (the
    // capability-gate rule every page follows).
    const PlatformCapabilities caps = backendCapabilities();
    struct ScopeRow {
        QString name;
        bool live;
    };
    const QList<ScopeRow> scope = {
        {QStringLiteral("host cpu / mem / load / net"), true},
        {QStringLiteral("per-process cpu / mem / fds"), true},
        {QStringLiteral("network sockets + listeners"), true},
        {QStringLiteral("per-process net throughput"), caps.perProcessNet},
        {QStringLiteral("per-process block i/o"), caps.perProcessDisk},
        {QStringLiteral("machine-wide disk scan"), caps.perProcessDiskScan},
        {QStringLiteral("tcp health counters"), caps.tcpCounters},
        {QStringLiteral("cgroup memory + oom"), caps.cgroups},
        {QStringLiteral("psi pressure"), caps.psi},
        {QStringLiteral("namespaces"), caps.namespaces},
        {QStringLiteral("gpu devices"), caps.gpu},
        {QStringLiteral("gpu per-process usage"), caps.gpuProcessData},
        {QStringLiteral("thermal / fan / power"), caps.sensors},
        {QStringLiteral("battery + ac"), caps.battery},
        {QStringLiteral("system services"), caps.systemServices},
        {QStringLiteral("journal / event log"), caps.journal},
        {QStringLiteral("file integrity (fim)"), caps.fim},
        {QStringLiteral("software inventory (sbom)"), caps.sbom},
        {QStringLiteral("instance metadata (cloud)"), true},
        {QStringLiteral("process signals"), caps.processSignals},
        {QStringLiteral("renice"), caps.processRenice},
        {QStringLiteral("i/o priority"), caps.processIonice},
        {QStringLiteral("oom score adjustment"), caps.processOomScore},
        {QStringLiteral("pause / resume"), caps.processPause},
    };
    int liveCount = 0;
    QStringList gated;
    for (const ScopeRow &entry : scope) {
        if (entry.live) {
            ++liveCount;
        } else {
            gated << entry.name;
        }
    }
    // Two lines instead of a 24-cell grid: the count is the fact, the gated
    // names are the caveat, and every gated page already says so where the
    // surface would be.
    QString scopeText =
        strong(QStringLiteral("%1 of %2").arg(liveCount).arg(scope.size()))
        + muted(QStringLiteral(" collection surfaces live on ") + platform)
        + QStringLiteral("<br/>")
        + (gated.isEmpty()
               ? muted(QStringLiteral("nothing is gated on this OS"))
               : muted(QStringLiteral("gated here: ")
                       + gated.join(QStringLiteral(", "))));
    m_settingsScope->setText(scopeText);

    refreshSettingsTiles();
}

void DashboardPanel::refreshSettingsTiles() {
    if (m_settingsTileVersion == nullptr) {
        return;
    }
    m_settingsTileVersion->setText(
        m_settings.version.isEmpty() ? QStringLiteral("--") : m_settings.version);
    if (m_settings.sampleIntervalMs >= 1000) {
        const int decimals = (m_settings.sampleIntervalMs % 1000) == 0 ? 0 : 1;
        m_settingsTileRefresh->setText(
            QStringLiteral("%1s").arg(
                m_settings.sampleIntervalMs / 1000.0, 0, 'f', decimals));
    } else {
        m_settingsTileRefresh->setText(
            QStringLiteral("%1ms").arg(m_settings.sampleIntervalMs));
    }
    const int monitors = m_monitorThreshold.isEmpty()
        ? int(defaultAlertRules().size())
        : int(m_monitorThreshold.size());
    m_settingsTileMonitors->setText(QString::number(monitors));

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    int silenced = 0;
    for (const SilenceRule &rule : m_silences) {
        if (silenceLive(rule, now)) {
            ++silenced;
        }
    }
    m_settingsTileSilenced->setText(QString::number(silenced));
    m_settingsTileSilenced->setStyleSheet(
        silenced > 0 ? QStringLiteral("color: %1;").arg(ui_theme::warn())
                     : QStringLiteral("color: %1;").arg(ui_theme::text()));
}

void DashboardPanel::copyDiagnosticsReport() {
    const QString version = m_settings.version.isEmpty()
        ? QStringLiteral("--")
        : m_settings.version;
    const QString configState = m_settings.configError.isEmpty()
        ? QStringLiteral("ok")
        : QStringLiteral("error: %1").arg(m_settings.configError);
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    int silenced = 0;
    for (const SilenceRule &rule : m_silences) {
        if (silenceLive(rule, now)) {
            ++silenced;
        }
    }
    const int monitors = m_monitorThreshold.isEmpty()
        ? int(defaultAlertRules().size())
        : int(m_monitorThreshold.size());

    QStringList lines;
    lines << QStringLiteral("crowsnest %1 (%2)").arg(version, m_osName);
    lines << QStringLiteral("config     %1  %2")
                 .arg(m_settings.configPath.isEmpty()
                          ? QStringLiteral("--")
                          : m_settings.configPath,
                      configState);
    lines << QStringLiteral("log        %1")
                 .arg(m_settings.logPath.isEmpty()
                          ? QStringLiteral("--")
                          : m_settings.logPath);
    lines << QStringLiteral("refresh    %1 ms").arg(m_settings.sampleIntervalMs);
    lines << QStringLiteral("monitors   %1 rule(s), %2 silenced")
                 .arg(monitors)
                 .arg(silenced);
    lines << QStringLiteral("autostart  %1")
                 .arg(m_settings.autostartLine.isEmpty()
                          ? QStringLiteral("--")
                          : m_settings.autostartLine);
    lines << QStringLiteral("prometheus %1")
                 .arg(m_settings.metricsLine.isEmpty()
                          ? QStringLiteral("--")
                          : m_settings.metricsLine);
    lines << QStringLiteral("webhook    %1")
                 .arg(m_settings.webhookLine.isEmpty()
                          ? QStringLiteral("--")
                          : m_settings.webhookLine);
    lines << QStringLiteral("remote     %1")
                 .arg(m_settings.remoteLine.isEmpty()
                          ? QStringLiteral("off - nothing leaves this machine")
                          : m_settings.remoteLine);
    lines << QStringLiteral("export     %1")
                 .arg(m_settings.exportLine.isEmpty()
                          ? QStringLiteral("--")
                          : m_settings.exportLine);
    lines << QStringLiteral("history    %1")
                 .arg(m_settings.historyLine.isEmpty()
                          ? QStringLiteral("--")
                          : m_settings.historyLine);
    lines << QStringLiteral("overlay    %1")
                 .arg(m_settings.overlayLine.isEmpty()
                          ? QStringLiteral("--")
                          : m_settings.overlayLine);
    lines << QStringLiteral("cloud      %1")
                 .arg(m_settings.cloudLine.isEmpty()
                          ? QStringLiteral("--")
                          : m_settings.cloudLine);
    lines << QStringLiteral("verbs      %1")
                 .arg(m_settings.verbsLine.isEmpty()
                          ? QStringLiteral("start stop restart status uninstall")
                          : m_settings.verbsLine);
    QGuiApplication::clipboard()->setText(lines.join(QLatin1Char('\n')));
    qInfo("[settings] diagnostics report copied (%d line(s))",
          int(lines.size()));

    if (auto *button = qobject_cast<QPushButton *>(sender())) {
        button->setText(QStringLiteral("COPIED"));
        QTimer::singleShot(1200, button, [button]() {
            button->setText(QStringLiteral("COPY REPORT"));
        });
    }
}

void DashboardPanel::setHistoryView(const HistoryViewInfo &view) {
    m_integrationInputs.history = view.enabled;
    m_integrationInputs.historySamples = view.count;
    updateIntegrations();
    const bool tierChanged = view.tier != m_historyView.tier;
    m_historyView = view;
    if (m_histSummary == nullptr) {
        return;
    }
    if (m_histTierHour != nullptr) {
        m_histTierHour->setEnabled(view.enabled);
        m_histTierDay->setEnabled(view.enabled && view.longTierAvailable);
        m_histTierDay->setToolTip(
            view.longTierAvailable
                ? QStringLiteral("a sample every %1 s, kept for a day")
                : QStringLiteral(
                      "the 24 h ring is not open on this machine"));
        const QSignalBlocker blockHour(m_histTierHour);
        const QSignalBlocker blockDay(m_histTierDay);
        m_histTierHour->setChecked(view.tier == 0);
        m_histTierDay->setChecked(view.tier == 1);
    }
    if (tierChanged) {
        // A different ring means a different window: never redraw the chart
        // from the previous tier's points.
        m_histWindowNewest = 0;
    }
    m_histSummary->setText(
        view.enabled
            ? historySummaryText(view.count, view.capacity, view.spanMs,
                                 view.bytes, view.intervalMs)
            : QStringLiteral("history: disabled ([history] enabled=false)"));
    m_histTileSamples->setText(
        view.enabled
            ? QStringLiteral("%1<span style=\"font-size:15px;color:%2;\">"
                             "/%3</span>")
                  .arg(view.count)
                  .arg(ui_theme::muted())
                  .arg(view.capacity)
            : QStringLiteral("--"));
    const qint64 seconds = view.spanMs / 1000;
    m_histTileSpan->setText(
        !view.enabled || view.count <= 1
            ? QStringLiteral("--")
            : (seconds < 90
                   ? QStringLiteral("%1 s").arg(seconds)
                   : (seconds < 5400
                          ? QStringLiteral("%1 min").arg(seconds / 60)
                          : QStringLiteral("%1 h").arg(seconds / 3600))));
    m_histTileDisk->setText(
        view.enabled && view.bytes > 0
            ? formatBytesCompact(quint64(view.bytes))
            : QStringLiteral("--"));
    m_histTileInterval->setText(
        view.enabled && view.intervalMs > 0
            ? QStringLiteral("%1 s").arg(view.intervalMs / 1000)
            : QStringLiteral("--"));

    if (m_histSlider != nullptr) {
        const int last = qMax(0, view.count - 1);
        const bool atEnd = m_histSlider->value() >= m_histSlider->maximum();
        const QSignalBlocker blocker(m_histSlider);
        m_histSlider->setRange(0, last);
        m_histSlider->setValue(atEnd ? last
                                     : qMin(m_histSlider->value(), last));
        m_histSlider->setEnabled(view.enabled && view.count > 1);
    }

    // publishHistory() only re-reads the ring every fifth tick, so most ticks
    // arrive without a window. Never redraw from an empty list: that blanked
    // the charts four ticks out of five.
    if (view.window.isEmpty()) {
        return;
    }
    const qint64 step = qMax<qint64>(1000, view.intervalMs);
    const bool rebuild = m_histWindowNewest == 0
        || view.newestMs < m_histWindowNewest
        || view.newestMs - m_histWindowNewest >= step * 5
        || view.count <= 1;
    if (!rebuild) {
        return;
    }
    m_histWindowNewest = view.newestMs;
    QList<double> cpu;
    QList<double> mem;
    cpu.reserve(view.window.size());
    mem.reserve(view.window.size());
    for (const ExportRow &row : view.window) {
        if (row.hostCpuPercent >= 0.0) {
            cpu.append(row.hostCpuPercent);
        }
        if (row.hostMemAvailableKb >= 0) {
            mem.append(double(row.hostMemAvailableKb) / (1024.0 * 1024.0));
        }
    }
    if (m_chartHistCpu != nullptr) {
        m_chartHistCpu->setValues(cpu);
    }
    if (m_chartHistMem != nullptr) {
        m_chartHistMem->setValues(mem);
    }
}

void DashboardPanel::setHistorySelection(const QString &position,
                                         const QString &detail) {
    if (m_histPos != nullptr) {
        m_histPos->setText(position);
    }
    if (m_histDetail != nullptr) {
        // One column group per line: the record text separates the app /
        // host / disk / net / tcp groups with " | " for logs, which reads
        // as a wall in a narrow card.
        const QStringList groups = detail.split(QStringLiteral(" | "));
        const QString joined = detail;
        QStringList lines;
        if (groups.size() >= 5) {
            lines << groups.at(0) + QStringLiteral(" | ") + groups.at(1)
                  << groups.at(2) + QStringLiteral(" | ") + groups.at(3)
                  << groups.mid(4).join(QStringLiteral(" | "));
        } else if (!joined.isEmpty()) {
            lines << joined;
        }
        for (int i = 0; i < m_histDetailLines.size(); ++i) {
            m_histDetailLines.at(i)->setText(
                i < lines.size() ? lines.at(i) : QString());
            m_histDetailLines.at(i)->setVisible(i < lines.size());
        }
    }
}

void DashboardPanel::setFocusStatus(const QString &text, bool canSetup) {
    if (m_settingsFocus == nullptr) {
        return;
    }
    if (m_settingsFocus->text() != text) {
        m_settingsFocus->setText(text);
    }
    if (m_focusSetupButton != nullptr) {
        m_focusSetupButton->setVisible(canSetup);
    }
}

void DashboardPanel::setSettingsInfo(const SettingsInfo &info) {
    m_integrationInputs.metrics =
        info.metricsLine.contains(QStringLiteral("http"));
    updateIntegrations();
    m_settings = info;
    applySettingsInfo();
}

void DashboardPanel::setOnboardingHidden(bool hidden) {
    if (m_onboardingCard != nullptr) {
        m_onboardingCard->setVisible(!hidden);
    }
}

void DashboardPanel::setIdentityStatus(const QString &text, bool ok) {
    if (m_identityStatus == nullptr) {
        return;
    }
    m_identityStatus->setText(text);
    m_identityStatus->setStyleSheet(
        QStringLiteral("color: %1;")
            .arg(ok ? ui_theme::ok() : ui_theme::crit()));
}

void DashboardPanel::setWebhookLine(const QString &line) {
    m_integrationInputs.webhook = line.contains(QStringLiteral("http"));
    updateIntegrations();
    m_settings.webhookLine = line;
    applySettingsInfo();
}

void DashboardPanel::setRemoteInfo(const RemoteInfo &info) {
    m_integrationInputs.relay = info.enabled;
    updateIntegrations();
    m_settings.remoteLine = info.rowText;
    if (m_remoteReport != nullptr) {
        m_remoteReport->setText(remoteReportCardText(info));
    }
    applySettingsInfo();
}

void DashboardPanel::setExportLine(const QString &line) {
    m_settings.exportLine = line;
    applySettingsInfo();
}

void DashboardPanel::setOverlayLine(const QString &line) {
    m_settings.overlayLine = line;
    applySettingsInfo();
}

void DashboardPanel::setMonitors(const QList<AlertRule> &rules) {
    for (const AlertRule &rule : rules) {
        if (auto *spin = m_monitorThreshold.value(rule.id)) {
            const QSignalBlocker blocker(spin);
            spin->setValue(rule.threshold);
        }
        if (auto *spin = m_monitorCycles.value(rule.id)) {
            const QSignalBlocker blocker(spin);
            spin->setValue(rule.sustained);
        }
    }

    // M75: the chart bands are the SAME editable monitors the alert engine
    // evaluates, so dragging a threshold moves the line on the chart instead
    // of letting the chart and the alert drift apart.
    if (m_chartCpu != nullptr) {
        m_chartCpu->setBands(chartBandsFrom(monitorBandsFor(
            rules, {QStringLiteral("app_cpu")})));
    }
    if (m_chartHostCpu != nullptr) {
        m_chartHostCpu->setBands(chartBandsFrom(monitorBandsFor(
            rules, {QStringLiteral("host_cpu")})));
    }
    if (m_chartSensorTemp != nullptr) {
        m_chartSensorTemp->setBands(chartBandsFrom(monitorBandsFor(
            rules, {QStringLiteral("host_temp")})));
    }

    if (m_silenceTarget != nullptr) {
        const QString previous = m_silenceTarget->currentText();
        const QSignalBlocker blocker(m_silenceTarget);
        m_silenceTarget->clear();
        for (const AlertRule &rule : rules) {
            m_silenceTarget->addItem(rule.id, rule.id);
        }
        const int restored = m_silenceTarget->findText(previous);
        if (restored >= 0) {
            m_silenceTarget->setCurrentIndex(restored);
        }
    }
    refreshSettingsTiles();
}

void DashboardPanel::setSilences(const QList<SilenceRule> &rules) {
    m_silences = rules;
    updateSilencesPanel();
    refreshSettingsTiles();
}

void DashboardPanel::updateSilencesPanel() {
    if (m_silenceSummary == nullptr || m_silenceList == nullptr) {
        return;
    }
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    m_silenceSummary->setText(silenceSummaryText(m_silences, now));
    QString text;
    QStringList rows;
    for (const SilenceRule &rule : m_silences) {
        rows.append(silenceRowText(rule, now).toHtmlEscaped());
    }
    if (rows.isEmpty()) {
        text = QStringLiteral("no silence windows");
    } else {
        text = rows.mid(0, 6).join(QStringLiteral("<br/>"));
    }
    m_silenceList->setTextFormat(Qt::RichText);
    m_silenceList->setText(text);
}

void DashboardPanel::requestSilence() {
    if (m_silenceTarget == nullptr || m_silenceMinutes == nullptr) {
        return;
    }
    QString matcher = m_silenceTarget->currentData().toString();
    if (matcher.isEmpty()) {
        matcher = m_silenceTarget->currentText().trimmed();
    }
    if (matcher.isEmpty()) {
        return;
    }
    emit silenceRequested(matcher, m_silenceMinutes->value());
}

void DashboardPanel::expireSelectedSilence() {
    if (m_silenceTarget == nullptr) {
        return;
    }
    QString matcher = m_silenceTarget->currentData().toString();
    if (matcher.isEmpty()) {
        matcher = m_silenceTarget->currentText().trimmed();
    }
    if (matcher.isEmpty()) {
        return;
    }
    emit silenceExpireRequested(matcher);
}

void DashboardPanel::copySettingCommand() {
    auto *button = qobject_cast<QPushButton *>(sender());
    if (button == nullptr) {
        return;
    }
    const QString command = button->property("command").toString();
    if (!command.isEmpty()) {
        QApplication::clipboard()->setText(command);
    }
}

QWidget *DashboardPanel::buildHistoryView() {
    auto *view = new QWidget(this);
    auto *content = new QWidget(view);
    content->setObjectName(QStringLiteral("ddScrollContent"));
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 12, 12, 8);
    layout->setSpacing(8);

    m_histTileSamples = new QLabel(QStringLiteral("--"), view);
    m_histTileSamples->setObjectName(QStringLiteral("ddHistTileSamples"));
    m_histTileSpan = new QLabel(QStringLiteral("--"), view);
    m_histTileSpan->setObjectName(QStringLiteral("ddHistTileSpan"));
    m_histTileDisk = new QLabel(QStringLiteral("--"), view);
    m_histTileDisk->setObjectName(QStringLiteral("ddHistTileDisk"));
    m_histTileInterval = new QLabel(QStringLiteral("--"), view);
    m_histTileInterval->setObjectName(QStringLiteral("ddHistTileInterval"));

    auto *tiles = new QHBoxLayout();
    tiles->setSpacing(10);
    tiles->addWidget(makeTile(QStringLiteral("SAMPLES"), m_histTileSamples,
                              nullptr, view), 1);
    m_histTileSamples->setTextFormat(Qt::RichText);
    tiles->addWidget(makeTile(QStringLiteral("SPAN"), m_histTileSpan,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("ON DISK"), m_histTileDisk,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("INTERVAL"), m_histTileInterval,
                              nullptr, view), 1);
    layout->addLayout(tiles);

    m_histSummary = new QLabel(QStringLiteral("--"), view);
    m_histSummary->setObjectName(QStringLiteral("ddHistSummary"));
    m_histSummary->setFont(monoFont(10));
    m_histSummary->setMinimumWidth(1);
    // Two tiers: the per-tick ring (one hour by default) and a long ring
    // written every 15 s (a day). The buttons say which window is on screen.
    m_histTierHour = new QPushButton(QStringLiteral("1 H"), view);
    m_histTierHour->setObjectName(QStringLiteral("ddHistTierHour"));
    m_histTierHour->setCheckable(true);
    m_histTierHour->setChecked(true);
    m_histTierHour->setCursor(Qt::PointingHandCursor);
    m_histTierHour->setFocusPolicy(Qt::NoFocus);
    m_histTierDay = new QPushButton(QStringLiteral("24 H"), view);
    m_histTierDay->setObjectName(QStringLiteral("ddHistTierDay"));
    m_histTierDay->setCheckable(true);
    m_histTierDay->setCursor(Qt::PointingHandCursor);
    m_histTierDay->setFocusPolicy(Qt::NoFocus);
    connect(m_histTierHour, &QPushButton::clicked, this, [this]() {
        m_histTierHour->setChecked(true);
        m_histTierDay->setChecked(false);
        emit historyTierRequested(0);
    });
    connect(m_histTierDay, &QPushButton::clicked, this, [this]() {
        m_histTierDay->setChecked(true);
        m_histTierHour->setChecked(false);
        emit historyTierRequested(1);
    });

    auto *historyBox = new QWidget(view);
    auto *historyLayout = new QVBoxLayout(historyBox);
    historyLayout->setContentsMargins(0, 0, 0, 0);
    historyLayout->setSpacing(6);
    historyLayout->addWidget(m_histSummary);
    auto *tierRow = new QHBoxLayout();
    tierRow->setContentsMargins(0, 0, 0, 0);
    tierRow->setSpacing(6);
    tierRow->addWidget(m_histTierHour);
    tierRow->addWidget(m_histTierDay);
    tierRow->addStretch(1);
    historyLayout->addLayout(tierRow);

    layout->addWidget(makeBanner(QStringLiteral("HISTORY"), ui_theme::accent(),
                                 view));
    layout->addWidget(makeCard(QStringLiteral("HISTORY"), historyBox, view));

    m_histPos = new QLabel(QStringLiteral("--"), view);
    m_histPos->setObjectName(QStringLiteral("ddHistPos"));
    m_histPos->setFont(monoFont(12, true));
    m_histPos->setMinimumWidth(1);
    // The record text carries five column groups; one QLabel per screen
    // line keeps every line at its natural single-line height instead of
    // relying on a multi-line size hint the layout does not reserve.
    m_histDetailLines.clear();
    for (int i = 0; i < 3; ++i) {
        auto *line = new QLabel(QStringLiteral("--"), view);
        line->setObjectName(i == 0
                                ? QStringLiteral("ddHistDetail")
                                : QStringLiteral("ddHistDetail%1").arg(i + 1));
        line->setFont(monoFont(9));
        line->setMinimumWidth(1);
        m_histDetailLines.append(line);
        if (i == 0) {
            m_histDetail = line;
        }
    }

    m_histSlider = new QSlider(Qt::Horizontal, view);
    m_histSlider->setObjectName(QStringLiteral("ddHistSlider"));
    m_histSlider->setRange(0, 0);
    m_histSlider->setSingleStep(1);
    m_histSlider->setPageStep(10);
    connect(m_histSlider, &QSlider::valueChanged, this, [this](int value) {
        if (!m_historyView.enabled || m_historyView.count <= 0) {
            return;
        }
        emit historySeekRequested(value);
    });

    m_histFirst = new QPushButton(QStringLiteral("|< FIRST"), view);
    m_histFirst->setObjectName(QStringLiteral("ddHistFirst"));
    m_histPrev = new QPushButton(QStringLiteral("< PREV"), view);
    m_histPrev->setObjectName(QStringLiteral("ddHistPrev"));
    m_histNext = new QPushButton(QStringLiteral("NEXT >"), view);
    m_histNext->setObjectName(QStringLiteral("ddHistNext"));
    m_histLast = new QPushButton(QStringLiteral("LATEST >|"), view);
    m_histLast->setObjectName(QStringLiteral("ddHistLast"));
    connect(m_histFirst, &QPushButton::clicked, this, [this]() {
        if (m_histSlider != nullptr) {
            m_histSlider->setValue(0);
        }
    });
    connect(m_histPrev, &QPushButton::clicked, this, [this]() {
        if (m_histSlider != nullptr) {
            m_histSlider->setValue(qMax(0, m_histSlider->value() - 1));
        }
    });
    connect(m_histNext, &QPushButton::clicked, this, [this]() {
        if (m_histSlider != nullptr) {
            m_histSlider->setValue(
                qMin(m_histSlider->maximum(), m_histSlider->value() + 1));
        }
    });
    connect(m_histLast, &QPushButton::clicked, this, [this]() {
        if (m_histSlider != nullptr) {
            m_histSlider->setValue(m_histSlider->maximum());
        }
    });

    auto *controls = new QHBoxLayout();
    controls->setSpacing(6);
    controls->addWidget(m_histFirst);
    controls->addWidget(m_histPrev);
    controls->addWidget(m_histNext);
    controls->addWidget(m_histLast);

    auto *rewindBox = new QWidget(view);
    auto *rewindLayout = new QVBoxLayout(rewindBox);
    rewindLayout->setContentsMargins(0, 0, 0, 0);
    rewindLayout->setSpacing(6);
    rewindLayout->addWidget(m_histPos);
    rewindLayout->addWidget(m_histSlider);
    rewindLayout->addLayout(controls);
    for (QLabel *line : m_histDetailLines) {
        rewindLayout->addWidget(line);
    }
    layout->addWidget(makeBanner(QStringLiteral("REWIND"),
                                 ui_theme::banner(), view));
    layout->addWidget(makeCard(QStringLiteral("REWIND"), rewindBox, view));

    m_chartHistCpu = new TimeseriesChart(view);
    m_chartHistCpu->setUnit(QStringLiteral("Percent"));
    m_chartHistCpu->setSeriesName(QStringLiteral("crowsnest.history.cpu"));
    m_chartHistMem = new TimeseriesChart(view);
    m_chartHistMem->setUnit(QStringLiteral("GB"));
    m_chartHistMem->setSeriesName(QStringLiteral("crowsnest.history.mem"));
    m_chartHistMem->setSeriesColors(QColor(ui_theme::seriesB()),
                                    QColor(ui_theme::seriesA()));

    auto *charts = new QHBoxLayout();
    charts->setSpacing(10);
    charts->addWidget(makeChartCard(QStringLiteral("stored host cpu"),
                                    m_chartHistCpu, view), 1);
    charts->addWidget(makeChartCard(QStringLiteral("stored mem available"),
                                    m_chartHistMem, view), 1);
    layout->addWidget(makeBanner(QStringLiteral("STORED WINDOW"),
                                 ui_theme::warn(), view));
    layout->addLayout(charts);
    layout->addStretch(1);

    auto *scroll = new QScrollArea(view);
    scroll->setObjectName(QStringLiteral("ddScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setWidget(content);
    content->setAttribute(Qt::WA_StyledBackground, true);
    auto *outer = new QVBoxLayout(view);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(scroll);
    return view;
}

QWidget *DashboardPanel::buildTimelineView() {
    auto *view = new QWidget(this);
    auto *content = new QWidget(view);
    content->setObjectName(QStringLiteral("ddScrollContent"));
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 12, 12, 8);
    layout->setSpacing(8);

    // --- Tiles. COUNT is the ring, ERRORS/WARNINGS are the two severity
    // levels that ever need action, SUBJECTS says how many things are
    // involved (the aggregation keys, not the events).
    m_tlTileEvents = new QLabel(QStringLiteral("--"), view);
    m_tlTileEvents->setObjectName(QStringLiteral("ddTlTileEvents"));
    m_tlTileErrors = new QLabel(QStringLiteral("--"), view);
    m_tlTileErrors->setObjectName(QStringLiteral("ddTlTileErrors"));
    m_tlTileWarnings = new QLabel(QStringLiteral("--"), view);
    m_tlTileWarnings->setObjectName(QStringLiteral("ddTlTileWarnings"));
    m_tlTileSubjects = new QLabel(QStringLiteral("--"), view);
    m_tlTileSubjects->setObjectName(QStringLiteral("ddTlTileSubjects"));
    auto *tiles = new QHBoxLayout();
    tiles->setSpacing(10);
    tiles->addWidget(makeTile(QStringLiteral("EVENTS"), m_tlTileEvents,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("ERRORS"), m_tlTileErrors,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("WARNINGS"), m_tlTileWarnings,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("SUBJECTS"), m_tlTileSubjects,
                              nullptr, view), 1);
    layout->addLayout(tiles);

    m_tlSummary = new QLabel(QStringLiteral("--"), view);
    m_tlSummary->setObjectName(QStringLiteral("ddTlSummary"));
    m_tlSummary->setFont(monoFont(9));
    m_tlSummary->setMinimumWidth(1);
    m_tlSummary->setWordWrap(true);
    layout->addWidget(m_tlSummary);

    layout->addWidget(makeBanner(QStringLiteral("EVENT STREAM"),
                                 ui_theme::banner(), view));

    auto *stream = new QWidget(view);
    auto *streamLayout = new QVBoxLayout(stream);
    streamLayout->setContentsMargins(0, 0, 0, 0);
    streamLayout->setSpacing(6);

    auto *filters = new QHBoxLayout();
    filters->setSpacing(6);
    m_tlKind = new QComboBox(stream);
    m_tlKind->setObjectName(QStringLiteral("ddTlKind"));
    m_tlKind->addItem(QStringLiteral("any kind"), QStringLiteral("any"));
    for (TimelineKind kind :
         {TimelineKind::Alert, TimelineKind::Incident, TimelineKind::ProcessAction,
          TimelineKind::ContainerAction, TimelineKind::ServiceAction,
          TimelineKind::FileChange, TimelineKind::Kubernetes,
          TimelineKind::Service, TimelineKind::Synthetic, TimelineKind::Cloud}) {
        m_tlKind->addItem(timelineKindName(kind), timelineKindName(kind));
    }
    connect(m_tlKind, &QComboBox::currentIndexChanged, this,
            [this](int) { rebuildTimelineRows(); });
    m_tlSearch = new QLineEdit(stream);
    m_tlSearch->setObjectName(QStringLiteral("ddTlSearch"));
    m_tlSearch->setPlaceholderText(
        QStringLiteral("filter subject, title or tag"));
    m_tlSearch->setClearButtonEnabled(true);
    connect(m_tlSearch, &QLineEdit::textChanged, this,
            [this](const QString &) { rebuildTimelineRows(); });
    m_tlClear = new QPushButton(QStringLiteral("CLEAR WINDOW"), stream);
    m_tlClear->setObjectName(QStringLiteral("ddTlClear"));
    m_tlClear->setVisible(false);
    connect(m_tlClear, &QPushButton::clicked, this,
            [this]() { emit timelineFocusCleared(); });
    filters->addWidget(m_tlKind);
    filters->addWidget(m_tlSearch, 1);
    filters->addWidget(m_tlClear);
    streamLayout->addLayout(filters);

    m_tlWindow = new QLabel(QString(), stream);
    m_tlWindow->setObjectName(QStringLiteral("ddTlWindow"));
    m_tlWindow->setFont(monoFont(9));
    m_tlWindow->setMinimumWidth(1);
    m_tlWindow->setVisible(false);
    streamLayout->addWidget(m_tlWindow);

    m_tlTable = new QTreeWidget(stream);
    m_tlTable->setObjectName(QStringLiteral("ddTlTable"));
    m_tlTable->setColumnCount(5);
    m_tlTable->setHeaderLabels({QStringLiteral("TIME"),
                                QStringLiteral("SEV"),
                                QStringLiteral("KIND"),
                                QStringLiteral("SUBJECT"),
                                QStringLiteral("EVENT")});
    m_tlTable->setRootIsDecorated(false);
    m_tlTable->setUniformRowHeights(true);
    m_tlTable->setAlternatingRowColors(false);
    m_tlTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_tlTable->setMinimumHeight(240);
    m_tlTable->setFont(monoFont(9));
    m_tlTable->headerItem()->setFont(0, monoFont(8, true));
    m_tlTable->headerItem()->setFont(1, monoFont(8, true));
    m_tlTable->headerItem()->setFont(2, monoFont(8, true));
    m_tlTable->headerItem()->setFont(3, monoFont(8, true));
    m_tlTable->headerItem()->setFont(4, monoFont(8, true));
    m_tlTable->setColumnWidth(0, 74);
    m_tlTable->setColumnWidth(1, 52);
    m_tlTable->setColumnWidth(2, 82);
    m_tlTable->setColumnWidth(3, 190);
    m_tlTable->header()->setStretchLastSection(true);
    connect(m_tlTable, &QTreeWidget::itemSelectionChanged, this,
            [this]() { updateTimelineDetail(); });
    streamLayout->addWidget(m_tlTable, 1);

    m_tlEmpty = new QLabel(timelineNoEventText(true), stream);
    m_tlEmpty->setObjectName(QStringLiteral("ddTlEmpty"));
    m_tlEmpty->setFont(monoFont(9));
    m_tlEmpty->setMinimumWidth(1);
    m_tlEmpty->setWordWrap(true);
    streamLayout->addWidget(m_tlEmpty);
    layout->addWidget(makeCard(QStringLiteral("STREAM"), stream, view), 1);

    layout->addWidget(makeBanner(QStringLiteral("SELECTED EVENT"),
                                 ui_theme::warn(), view));
    m_tlDetail = new QLabel(QStringLiteral("--"), view);
    m_tlDetail->setObjectName(QStringLiteral("ddTlDetail"));
    m_tlDetail->setFont(monoFont(9));
    m_tlDetail->setMinimumWidth(1);
    m_tlDetail->setTextFormat(Qt::PlainText);
    m_tlDetail->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    m_tlDetail->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Maximum);
    layout->addWidget(makeCard(QStringLiteral("DETAIL"), m_tlDetail, view));

    auto *scroll = new QScrollArea(view);
    scroll->setObjectName(QStringLiteral("ddScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setWidget(content);
    content->setAttribute(Qt::WA_StyledBackground, true);
    auto *outer = new QVBoxLayout(view);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(scroll);
    return view;
}

void DashboardPanel::showTimeline() {
    if (m_tlRowIndex >= 0 && m_rail != nullptr) {
        m_rail->setCurrentRow(m_tlRowIndex);
    }
}

void DashboardPanel::setTimeline(const TimelineViewInfo &info) {
    m_timelineInfo = info;
    if (m_tlSummary == nullptr) {
        return;
    }
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const QList<TimelineEvent> &source =
        info.focus ? info.focusEvents : info.events;
    const int errors = timelineCountWith(source, TimelineSeverity::Error);
    const int warnings = timelineCountWith(source, TimelineSeverity::Warning);
    if (m_tlTileEvents != nullptr) {
        m_tlTileEvents->setText(QString::number(source.size()));
    }
    if (m_tlTileErrors != nullptr) {
        m_tlTileErrors->setText(QString::number(errors));
        m_tlTileErrors->setStyleSheet(errors > 0
            ? QStringLiteral("color:%1;").arg(ui_theme::crit())
            : QString());
    }
    if (m_tlTileWarnings != nullptr) {
        m_tlTileWarnings->setText(QString::number(warnings));
        m_tlTileWarnings->setStyleSheet(warnings > 0
            ? QStringLiteral("color:%1;").arg(ui_theme::warn())
            : QString());
    }
    if (m_tlTileSubjects != nullptr) {
        m_tlTileSubjects->setText(
            QString::number(timelineSubjects(source).size()));
    }
    m_tlSummary->setText(timelineSummaryText(info.focus ? info.focusEvents
                                                        : info.events,
                                             now, info.capacity, info.enabled));
    if (m_tlWindow != nullptr) {
        m_tlWindow->setVisible(info.focus);
        if (info.focus) {
            m_tlWindow->setText(timelineWindowText(
                info.focusMs, info.focusWindowMs, int(info.focusEvents.size())));
        }
    }
    if (m_tlClear != nullptr) {
        m_tlClear->setVisible(info.focus);
    }
    if (m_tlEmpty != nullptr) {
        m_tlEmpty->setText(timelineNoEventText(info.enabled));
        m_tlEmpty->setVisible(source.isEmpty());
    }
    rebuildTimelineRows();
    applyChartEvents();
}

void DashboardPanel::rebuildTimelineRows() {
    if (m_tlTable == nullptr) {
        return;
    }
    const TimelineViewInfo &info = m_timelineInfo;
    const QList<TimelineEvent> &source =
        info.focus ? info.focusEvents : info.events;
    TimelineKind kind = TimelineKind::Other;
    if (m_tlKind != nullptr) {
        kind = timelineKindFromName(m_tlKind->currentData().toString());
    }
    const QString needle = m_tlSearch != nullptr ? m_tlSearch->text()
                                                 : QString();
    // The page is republished on a slow cadence so the ages stay true; the
    // rows only rebuild when something actually changed, otherwise a rebuild
    // every fifth tick would keep stealing the user's selection.
    const QString signature =
        QStringLiteral("%1|%2|%3|%4|%5|%6")
            .arg(source.size())
            .arg(info.newestMs)
            .arg(info.focus ? info.focusMs : 0)
            .arg(int(kind))
            .arg(needle)
            .arg(info.enabled ? 1 : 0);
    if (signature == m_tlSignature) {
        return;
    }
    m_tlSignature = signature;
    qint64 keepMs = 0;
    QString keepSubject;
    if (auto *selected = m_tlTable->currentItem()) {
        keepMs = selected->data(0, Qt::UserRole).toLongLong();
        keepSubject = selected->text(3);
    }
    m_tlRows = timelineFilter(source, kind, needle);
    if (m_tlEmpty != nullptr) {
        m_tlEmpty->setVisible(m_tlRows.isEmpty());
        if (m_tlRows.isEmpty() && (!source.isEmpty())
            && !(m_tlSearch != nullptr && m_tlSearch->text().trimmed().isEmpty()
                 && kind == TimelineKind::Other)) {
            m_tlEmpty->setText(QStringLiteral("no event matches this filter"));
        } else if (m_tlRows.isEmpty()) {
            m_tlEmpty->setText(timelineNoEventText(info.enabled));
        }
    }

    QSignalBlocker blocker(m_tlTable);
    m_tlTable->clear();
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    for (const TimelineEvent &event : m_tlRows) {
        auto *row = new QTreeWidgetItem(m_tlTable);
        const QString clock = QDateTime::fromMSecsSinceEpoch(event.atMs)
                                  .toString(QStringLiteral("HH:mm:ss"));
        row->setText(0, clock);
        row->setText(1, timelineSeverityName(event.severity));
        row->setText(2, timelineKindName(event.kind));
        row->setText(3, event.subject.isEmpty() ? QStringLiteral("-")
                                                : event.subject);
        row->setText(4, event.title.isEmpty() ? event.detail : event.title);
        QColor ink = ui_theme::text();
        if (event.severity == TimelineSeverity::Error) {
            ink = ui_theme::crit();
        } else if (event.severity == TimelineSeverity::Warning) {
            ink = ui_theme::warn();
        } else if (event.severity == TimelineSeverity::Ok) {
            ink = ui_theme::ok();
        }
        row->setForeground(1, ink);
        row->setForeground(0, QColor(ui_theme::dim()));
        row->setForeground(3, QColor(ui_theme::dim()));
        row->setData(0, Qt::UserRole, event.atMs);
        row->setToolTip(0, timelineDetailText(event, now));
        row->setToolTip(4, timelineDetailText(event, now));
    }
    QTreeWidgetItem *restore = nullptr;
    if (keepMs != 0) {
        for (int i = 0; i < m_tlTable->topLevelItemCount(); ++i) {
            QTreeWidgetItem *item = m_tlTable->topLevelItem(i);
            if (item->data(0, Qt::UserRole).toLongLong() == keepMs
                && item->text(3) == keepSubject) {
                restore = item;
                break;
            }
        }
    }
    if (restore != nullptr) {
        m_tlTable->setCurrentItem(restore);
    } else if (!m_tlRows.isEmpty()) {
        m_tlTable->setCurrentItem(m_tlTable->topLevelItem(0));
    }
    blocker.unblock();
    updateTimelineDetail();
}

void DashboardPanel::updateTimelineDetail() {
    if (m_tlDetail == nullptr) {
        return;
    }
    auto *row = m_tlTable != nullptr ? m_tlTable->currentItem() : nullptr;
    if (row == nullptr) {
        m_tlDetail->setText(QStringLiteral("--"));
        return;
    }
    const int index = m_tlTable->indexOfTopLevelItem(row);
    if (index < 0 || index >= m_tlRows.size()) {
        m_tlDetail->setText(QStringLiteral("--"));
        return;
    }
    m_tlDetail->setText(timelineDetailText(
        m_tlRows.at(index), QDateTime::currentMSecsSinceEpoch()));
}

// Hand the event ring to every live chart as annotation ticks. Charts with a
// replaced series (the stored-window panels) carry no sample clock and skip
// them; charts whose window does not reach an event skip that event. The ring
// is already bounded, so this stays a paint-time loop over <256 items.
void DashboardPanel::applyChartEvents() {
    if (!m_timelineInfo.markers) {
        // Switching markers off clears the ticks that are already drawn;
        // leaving them behind would make the switch look broken.
        for (TimeseriesChart *chart : findChildren<TimeseriesChart *>()) {
            chart->setEvents(QList<ChartEvent>());
        }
        return;
    }
    const QList<TimelineEvent> &source =
        m_timelineInfo.focus ? m_timelineInfo.focusEvents
                             : m_timelineInfo.events;
    QList<ChartEvent> markers;
    const int start = qMax(0, int(source.size()) - 96);
    markers.reserve(source.size() - start);
    for (int i = start; i < source.size(); ++i) {
        ChartEvent marker;
        marker.atMs = source.at(i).atMs;
        marker.severity = timelineSeverityRank(source.at(i).severity);
        marker.label = QStringLiteral("%1 %2 - %3")
                           .arg(timelineSeverityName(source.at(i).severity),
                                timelineKindName(source.at(i).kind),
                                source.at(i).title.isEmpty()
                                    ? source.at(i).detail
                                    : source.at(i).title);
        markers.append(marker);
    }
    for (TimeseriesChart *chart : findChildren<TimeseriesChart *>()) {
        chart->setEvents(markers);
    }
}

QWidget *DashboardPanel::buildCloudView() {
    auto *view = new QWidget(this);
    // Three readings of one account: what is in it, what it costs, and what is
    // left behind. A single 2,500 px column made the reader scroll past the
    // spend to reach the account; each question gets its own screen.
    auto makeCloudPage = [&view]() {
        auto *page = new QWidget(view);
        page->setObjectName(QStringLiteral("ddScrollContent"));
        page->setAttribute(Qt::WA_StyledBackground, true);
        auto *scroll = new QScrollArea(view);
        scroll->setObjectName(QStringLiteral("ddScroll"));
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        scroll->setWidget(page);
        auto *column = new QVBoxLayout(page);
        column->setContentsMargins(12, 12, 12, 8);
        column->setSpacing(8);
        return qMakePair(scroll, column);
    };
    const QPair<QScrollArea *, QVBoxLayout *> accountPage = makeCloudPage();
    const QPair<QScrollArea *, QVBoxLayout *> spendPage = makeCloudPage();
    const QPair<QScrollArea *, QVBoxLayout *> hygienePage = makeCloudPage();

    // --- Instance tiles. ACCRUED is explicitly "this boot": a reboot resets
    // host uptime, so the figure is the cost of the current boot. AGE is the
    // provider's launch time (the fleet listing, M83); the local host cannot
    // know it, so it reads "--" until the listing answers.
    m_cloudTileProvider = new QLabel(QStringLiteral("--"), view);
    m_cloudTileProvider->setObjectName(QStringLiteral("ddCloudTileProvider"));
    m_cloudTileAge = new QLabel(QStringLiteral("--"), view);
    m_cloudTileAge->setObjectName(QStringLiteral("ddCloudTileAge"));
    m_cloudTileAccrued = new QLabel(QStringLiteral("--"), view);
    m_cloudTileAccrued->setObjectName(QStringLiteral("ddCloudTileAccrued"));
    m_cloudTileMonthly = new QLabel(QStringLiteral("--"), view);
    m_cloudTileMonthly->setObjectName(QStringLiteral("ddCloudTileMonthly"));

    auto *tiles = new QHBoxLayout();
    tiles->setSpacing(10);
    tiles->addWidget(makeTile(QStringLiteral("PROVIDER"), m_cloudTileProvider,
                              nullptr, view), 1);
    tiles->addWidget(
        makeTile(QStringLiteral("AGE"), m_cloudTileAge, &m_cloudTileAgeNote,
                 view),
        1);
    auto *accruedTile = makeTile(QStringLiteral("ACCRUED (BOOT)"),
                                 m_cloudTileAccrued, nullptr, view);
    tiles->addWidget(accruedTile, 1);
    tiles->addWidget(makeTile(QStringLiteral("$/MONTH"), m_cloudTileMonthly,
                              nullptr, view), 1);
    // The captions change with the scope: on a laptop the numbers describe the
    // selected instance, not "this boot" (there is no this-boot cost).
    m_cloudTileAccruedCaption =
        accruedTile->findChild<QLabel *>(QStringLiteral("ddCardTitle"));

    // --- Identity from the instance metadata service (the same document the
    // Datadog agent's cloud-provider client reads).
    m_cloudSummary = new QLabel(QStringLiteral("--"), view);
    m_cloudSummary->setObjectName(QStringLiteral("ddCloudSummary"));
    m_cloudSummary->setFont(monoFont(11));
    m_cloudSummary->setWordWrap(true);
    m_cloudSummary->setMinimumWidth(1);

    m_cloudDetail = new QLabel(QStringLiteral("--"), view);
    m_cloudDetail->setObjectName(QStringLiteral("ddCloudDetail"));
    m_cloudDetail->setFont(monoFont(10));
    m_cloudDetail->setWordWrap(false);
    m_cloudDetail->setMinimumWidth(1);

    auto *identityBanner = makeBanner(QStringLiteral("THIS HOST"),
                                      ui_theme::accent(), view);
    // Two cards stacked the same two facts behind two headers and two frames;
    // one card with the summary line above the detail is both shorter and a
    // truer reading order (what this box is, then its identity).
    auto *hostBody = new QWidget(view);
    auto *hostLayout = new QVBoxLayout(hostBody);
    hostLayout->setContentsMargins(0, 0, 0, 0);
    hostLayout->setSpacing(8);
    hostLayout->addWidget(m_cloudSummary);
    hostLayout->addWidget(m_cloudDetail);
    auto *hostCard = makeCard(QStringLiteral("this instance"), hostBody, view,
                              false);

    // --- Account inventory from the provider's own CLI. This is the only
    // place the launch time (and therefore the instance age) exists.
    m_chartCloudFleet = new TimeseriesChart(view);
    m_chartCloudFleet->setObjectName(QStringLiteral("ddCloudFleetChart"));
    m_chartCloudFleet->setUnit(QStringLiteral("inst"));
    m_chartCloudFleet->setSeriesName(
        QStringLiteral("crowsnest.cloud.fleet_running"));
    m_chartCloudFleet->setIntegerAxis(true);

    m_cloudFleetSummary = new QLabel(QStringLiteral("--"), view);
    m_cloudFleetSummary->setObjectName(
        QStringLiteral("ddCloudFleetSummary"));
    m_cloudFleetSummary->setFont(monoFont(10));
    m_cloudFleetSummary->setWordWrap(true);
    m_cloudFleetSummary->setMinimumWidth(1);

    auto *accountBanner = makeBanner(QStringLiteral("ACCOUNT"),
                                     ui_theme::banner(), view);
    auto *fleetHead = new QHBoxLayout;
    fleetHead->setSpacing(8);
    m_cloudPreflight = new QLabel(QStringLiteral("--"), view);
    m_cloudPreflight->setObjectName(QStringLiteral("ddCloudPreflight"));
    m_cloudPreflight->setFont(monoFont(9));
    m_cloudPreflight->setWordWrap(true);
    m_cloudPreflight->setMinimumWidth(1);
    fleetHead->addWidget(m_cloudPreflight, 1);
    m_cloudRefresh = new QPushButton(QStringLiteral("CHECK NOW"), view);
    m_cloudRefresh->setObjectName(QStringLiteral("ddCloudRefresh"));
    m_cloudRefresh->setFont(monoFont(10));
    m_cloudRefresh->setCursor(Qt::PointingHandCursor);
    m_cloudRefresh->setFocusPolicy(Qt::NoFocus);
    m_cloudRefresh->setToolTip(
        QStringLiteral("list the account now instead of waiting for the next "
                       "poll"));
    connect(m_cloudRefresh, &QPushButton::clicked, this,
            &DashboardPanel::cloudRefreshRequested);
    fleetHead->addWidget(m_cloudRefresh, 0);
    // The summary and the fleet-size chart share one row: stacked, they pushed
    // the table (and the selected instance's detail) below the fold, which is
    // where the answer actually is.
    auto *fleetTop = new QHBoxLayout;
    fleetTop->setSpacing(10);
    fleetTop->addWidget(
        makeCard(QStringLiteral("inventory"), m_cloudFleetSummary, view), 3);
    fleetTop->addWidget(
        makeChartCard(QStringLiteral("running instances"), m_chartCloudFleet,
                      view),
        2);

    m_cloudFleet = new QTreeWidget(view);
    m_cloudFleet->setObjectName(QStringLiteral("ddCloudFleet"));
    m_cloudFleet->setColumnCount(7);
    // Identity before detail: with several accounts the account is what makes
    // a row actionable, and a last column is the first one a narrow window
    // clips.
    m_cloudFleet->setHeaderLabels({QStringLiteral("NAME"),
                                   QStringLiteral("ACCOUNT"),
                                   QStringLiteral("TYPE"),
                                   QStringLiteral("REGION"),
                                   QStringLiteral("STATE"),
                                   QStringLiteral("AGE"),
                                   QStringLiteral("$/MO")});
    m_cloudFleet->setRootIsDecorated(false);
    m_cloudFleet->setSelectionMode(QAbstractItemView::SingleSelection);
    m_cloudFleet->setFocusPolicy(Qt::ClickFocus);
    m_cloudFleet->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int column = 1; column < 7; ++column) {
        m_cloudFleet->header()->setSectionResizeMode(
            column, QHeaderView::ResizeToContents);
    }
    // M166: what the orchestrator wanted, beside what the listing saw. The
    // gap is the finding: a group at 2/3 is a launch problem.
    m_cloudAsg = new QTreeWidget(view);
    m_cloudAsg->setObjectName(QStringLiteral("ddCloudAsg"));
    m_cloudAsg->setColumnCount(5);
    m_cloudAsg->setHeaderLabels({QStringLiteral("GROUP"),
                                 QStringLiteral("REGION"),
                                 QStringLiteral("DESIRED"),
                                 QStringLiteral("SEEN"),
                                 QStringLiteral("RUNNING")});
    m_cloudAsg->setRootIsDecorated(false);
    m_cloudAsg->setSelectionMode(QAbstractItemView::NoSelection);
    m_cloudAsg->setFocusPolicy(Qt::NoFocus);
    m_cloudAsg->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int column = 1; column < 5; ++column) {
        m_cloudAsg->header()->setSectionResizeMode(
            column, QHeaderView::ResizeToContents);
    }
    m_cloudAsgNote = new QLabel(QStringLiteral("--"), view);
    m_cloudAsgNote->setObjectName(QStringLiteral("ddCloudAsgNote"));
    m_cloudAsgNote->setFont(monoFont(9));
    m_cloudAsgNote->setWordWrap(true);
    m_cloudAsgNote->setMinimumWidth(1);

    // The tag audit: the CMDB-decay question in one line.
    m_cloudTags = new QLabel(QStringLiteral("--"), view);
    m_cloudTags->setObjectName(QStringLiteral("ddCloudTags"));
    m_cloudTags->setFont(monoFont(10));
    m_cloudTags->setWordWrap(true);
    m_cloudTags->setMinimumWidth(1);

    // Hug the rows: the table decides its own height (fitTableHeight is called
    // on every rebuild), so the card cannot reserve blank space.
    auto *instancesCard = makeCard(QStringLiteral("instances"), m_cloudFleet,
                                   view, false);

    // Capacity and tag coverage answer one question each about the same list,
    // so they sit side by side instead of stacking 550 px of full-width cards.
    auto *capacityBody = new QWidget(view);
    auto *capacityLayout = new QVBoxLayout(capacityBody);
    capacityLayout->setContentsMargins(0, 0, 0, 0);
    capacityLayout->setSpacing(6);
    capacityLayout->addWidget(m_cloudAsg);
    capacityLayout->addWidget(m_cloudAsgNote);
    auto *capacityCard = makeCard(QStringLiteral("capacity (auto scaling)"),
                                  capacityBody, view, false);
    // Selecting a row shows everything the provider reported about it: the
    // image is the only place the distribution is named, and the launch
    // settings (key, tenancy, IMDSv2, security groups) are what "how was this
    // box started" actually means.
    auto *detailBox = new QWidget(view);
    auto *detailLayout = new QHBoxLayout(detailBox);
    detailLayout->setContentsMargins(0, 0, 0, 0);
    detailLayout->setSpacing(18);
    m_cloudFleetDetail = new QLabel(QStringLiteral("--"), detailBox);
    m_cloudFleetDetail->setObjectName(QStringLiteral("ddCloudFleetDetail"));
    m_cloudFleetDetail->setFont(monoFont(10));
    m_cloudFleetDetail->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    m_cloudFleetDetail->setWordWrap(true);
    m_cloudFleetDetail->setMinimumWidth(1);
    m_cloudFleetDetailB = new QLabel(QString(), detailBox);
    m_cloudFleetDetailB->setObjectName(QStringLiteral("ddCloudFleetDetailB"));
    m_cloudFleetDetailB->setFont(monoFont(10));
    m_cloudFleetDetailB->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    m_cloudFleetDetailB->setWordWrap(true);
    m_cloudFleetDetailB->setMinimumWidth(1);
    detailLayout->addWidget(m_cloudFleetDetail, 1);
    detailLayout->addWidget(m_cloudFleetDetailB, 1);
    connect(m_cloudFleet, &QTreeWidget::itemSelectionChanged, this, [this]() {
        const QList<QTreeWidgetItem *> selected = m_cloudFleet->selectedItems();
        if (selected.isEmpty()) {
            return;
        }
        const int index = m_cloudFleet->indexOfTopLevelItem(selected.first());
        if (index < 0 || index >= m_cloudFleetRows.size()) {
            return;
        }
        m_cloudFleetSelectedId = m_cloudFleetRows.at(index).instanceId;
        QString left;
        QString right;
        splitFleetDetail(fleetInstanceDetailText(m_cloudFleetRows.at(index)),
                         &left, &right);
        m_cloudFleetDetail->setText(left);
        m_cloudFleetDetailB->setText(right);
    });
    auto *detailCard =
        makeCard(QStringLiteral("selected instance"), detailBox, view);
    m_cloudFleetNote = new QLabel(fleetTableNote(), view);
    m_cloudFleetNote->setObjectName(QStringLiteral("ddCloudFleetNote"));
    m_cloudFleetNote->setFont(monoFont(9));
    m_cloudFleetNote->setWordWrap(true);
    m_cloudFleetNote->setMinimumWidth(1);

    // --- M91: the terraform state diffed against the listing above. Read-only
    // both ways: it names drift, it never applies, imports or destroys.
    m_cloudIac = new QLabel(QStringLiteral("--"), view);
    m_cloudIac->setObjectName(QStringLiteral("ddCloudIac"));
    m_cloudIac->setFont(monoFont(10));
    m_cloudIac->setWordWrap(false);
    m_cloudIac->setMinimumWidth(1);

    // Niche, and off by default: the whole section hides until a state file is
    // configured instead of occupying a banner on every account.
    m_cloudIacSection = new QWidget(view);
    auto *iacLayout = new QVBoxLayout(m_cloudIacSection);
    iacLayout->setContentsMargins(0, 0, 0, 0);
    iacLayout->setSpacing(8);
    iacLayout->addWidget(makeBanner(QStringLiteral("IAC DRIFT"),
                                    ui_theme::warn(), m_cloudIacSection));
    iacLayout->addWidget(makeCollapsibleCard(
        QStringLiteral("terraform state vs the account"), m_cloudIac,
        QStringLiteral("state vs the account - open to compare"),
        m_cloudIacSection));

    // --- Rate / accrual / projection, with the import date that decides how
    // much the number is worth.
    m_cloudCost = new QLabel(QStringLiteral("--"), view);
    m_cloudCost->setObjectName(QStringLiteral("ddCloudCost"));
    m_cloudCost->setFont(monoFont(10));
    m_cloudCost->setWordWrap(false);
    m_cloudCost->setMinimumWidth(1);

    auto *costBanner = makeBanner(QStringLiteral("COST MODEL"),
                                  ui_theme::banner(), view);
    auto *costCard = makeCollapsibleCard(
        QStringLiteral("rate · accrual · projection"), m_cloudCost,
        QStringLiteral("the rate applied, this boot's accrual and the month "
                       "projection"),
        view);

    // --- Focused-app share: the instance rate split by the CPU the app
    // actually used, charged against this box's vCPU count.
    m_chartCloudApp = new TimeseriesChart(view);
    m_chartCloudApp->setObjectName(QStringLiteral("ddCloudChart"));
    m_chartCloudApp->setUnit(QStringLiteral("$/hr"));
    m_chartCloudApp->setSeriesName(QStringLiteral("crowsnest.cloud.app_cost"));

    m_cloudApp = new QLabel(QStringLiteral("--"), view);
    m_cloudApp->setObjectName(QStringLiteral("ddCloudApp"));
    m_cloudApp->setFont(monoFont(10));
    m_cloudApp->setWordWrap(false);
    m_cloudApp->setMinimumWidth(1);

    auto *appChartCard = makeChartCard(
        QStringLiteral("focused app $/hour"), m_chartCloudApp, view);
    auto *appCard = makeCard(QStringLiteral("focused app"), m_cloudApp, view);

    m_cloudConsumers = new QTreeWidget(view);
    m_cloudConsumers->setObjectName(QStringLiteral("ddCloudConsumers"));
    m_cloudConsumers->setColumnCount(4);
    m_cloudConsumers->setHeaderLabels({QStringLiteral("Process"),
                                       QStringLiteral("PID"),
                                       QStringLiteral("CPU %"),
                                       QStringLiteral("$/hr")});
    m_cloudConsumers->setRootIsDecorated(false);
    m_cloudConsumers->setSelectionMode(QAbstractItemView::NoSelection);
    m_cloudConsumers->setFocusPolicy(Qt::NoFocus);
    m_cloudConsumers->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int column = 1; column < 4; ++column) {
        m_cloudConsumers->header()->setSectionResizeMode(
            column, QHeaderView::ResizeToContents);
    }
    auto *consumersCard = makeCard(
        QStringLiteral("TOP PROCESSES IN THE FOCUSED APP"), m_cloudConsumers,
        view);

    // --- M85: what the provider actually billed. The estimate above comes
    // from a rate file; this comes from the provider's own cost API, so the
    // two numbers are labelled differently on purpose.
    m_chartCloudSpend = new TimeseriesChart(view);
    m_chartCloudSpend->setObjectName(QStringLiteral("ddCloudSpendChart"));
    m_chartCloudSpend->setUnit(QStringLiteral("$"));
    m_chartCloudSpend->setSeriesName(
        QStringLiteral("crowsnest.cloud.spend_daily"));

    m_cloudSpendSummary = new QLabel(QStringLiteral("--"), view);
    m_cloudSpendSummary->setObjectName(
        QStringLiteral("ddCloudSpendSummary"));
    m_cloudSpendSummary->setFont(monoFont(10));
    m_cloudSpendSummary->setWordWrap(true);
    m_cloudSpendSummary->setMinimumWidth(1);

    m_cloudSpendDetail = new QLabel(QStringLiteral("--"), view);
    m_cloudSpendDetail->setObjectName(QStringLiteral("ddCloudSpendDetail"));
    m_cloudSpendDetail->setFont(monoFont(10));
    m_cloudSpendDetail->setWordWrap(true);
    m_cloudSpendDetail->setMinimumWidth(1);

    m_cloudSpendServices = new QTreeWidget(view);
    m_cloudSpendServices->setObjectName(QStringLiteral("ddCloudSpendServices"));
    m_cloudSpendServices->setColumnCount(2);
    m_cloudSpendServices->setHeaderLabels({QStringLiteral("SERVICE"),
                                          QStringLiteral("$ / SHARE")});
    m_cloudSpendServices->setRootIsDecorated(false);
    m_cloudSpendServices->setSelectionMode(QAbstractItemView::NoSelection);
    m_cloudSpendServices->setFocusPolicy(Qt::NoFocus);
    m_cloudSpendServices->header()->setSectionResizeMode(
        0, QHeaderView::Stretch);
    m_cloudSpendServices->header()->setSectionResizeMode(
        1, QHeaderView::ResizeToContents);

    // M167: what each team (tag value) costs. The account column exists even
    // when it is empty, so a multi-account split does not reflow the table.
    m_cloudTeams = new QTreeWidget(view);
    m_cloudTeams->setObjectName(QStringLiteral("ddCloudTeams"));
    m_cloudTeams->setColumnCount(3);
    m_cloudTeams->setHeaderLabels({QStringLiteral("TEAM"),
                                   QStringLiteral("$ / SHARE"),
                                   QStringLiteral("ACCOUNT")});
    m_cloudTeams->setRootIsDecorated(false);
    m_cloudTeams->setSelectionMode(QAbstractItemView::NoSelection);
    m_cloudTeams->setFocusPolicy(Qt::NoFocus);
    m_cloudTeams->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int column = 1; column < 3; ++column) {
        m_cloudTeams->header()->setSectionResizeMode(
            column, QHeaderView::ResizeToContents);
    }
    m_cloudTeamsNote = new QLabel(cloudSpendGroupsNote(QString()), view);
    m_cloudTeamsNote->setObjectName(QStringLiteral("ddCloudTeamsNote"));
    m_cloudTeamsNote->setFont(monoFont(9));
    m_cloudTeamsNote->setWordWrap(true);
    m_cloudTeamsNote->setMinimumWidth(1);

    m_cloudSpendNote = new QLabel(cloudSpendNote(), view);
    m_cloudSpendNote->setObjectName(QStringLiteral("ddCloudSpendNote"));
    m_cloudSpendNote->setFont(monoFont(9));
    m_cloudSpendNote->setWordWrap(true);
    m_cloudSpendNote->setMinimumWidth(1);

    auto *spendBanner = makeBanner(QStringLiteral("BILLED SPEND"),
                                   ui_theme::warn(), view);
    auto *spendChartCard =
        makeChartCard(QStringLiteral("daily spend"), m_chartCloudSpend, view);
    // The total and its breakdown are one subject: one card, one header, the
    // summary over the detail. Side by side was shorter but wrapped the
    // headline at the console's real width, which reads worse than a line.
    auto *spendFacts = new QWidget(view);
    auto *spendFactsLayout = new QVBoxLayout(spendFacts);
    spendFactsLayout->setContentsMargins(0, 0, 0, 0);
    spendFactsLayout->setSpacing(8);
    spendFactsLayout->addWidget(m_cloudSpendSummary);
    spendFactsLayout->addWidget(m_cloudSpendDetail);
    auto *spendSummaryCard = makeCard(QStringLiteral("month to date"),
                                      spendFacts, view, false);
    auto *spendServicesCard = makeCard(QStringLiteral("by service"),
                                       m_cloudSpendServices, view, false);
    // The note belongs to the tag table, not the page: keeping it inside the
    // card is what lets the two tables share a row without a stray line.
    auto *teamsBody = new QWidget(view);
    auto *teamsLayout = new QVBoxLayout(teamsBody);
    teamsLayout->setContentsMargins(0, 0, 0, 0);
    teamsLayout->setSpacing(6);
    teamsLayout->addWidget(m_cloudTeams);
    teamsLayout->addWidget(m_cloudTeamsNote);
    auto *spendTeamsCard = makeCard(QStringLiteral("by tag"), teamsBody, view,
                                    false);

    // --- M84: the outbound footprint. Every network action Crowsnest takes on
    // its own, its cadence and the measured cost of the last sweep, plus the
    // two guarantees (no credentials, read-only). Stated on the page, not
    // buried in docs.
    m_cloudFootprint = new QLabel(QStringLiteral("--"), view);
    m_cloudFootprint->setObjectName(QStringLiteral("ddCloudFootprint"));
    m_cloudFootprint->setFont(monoFont(9));
    m_cloudFootprint->setWordWrap(true);
    m_cloudFootprint->setMinimumWidth(1);

    // Read once, so it folds: Grafana's row-collapse contract (a row keeps its
    // title and a summary and hides its panels), applied to reference text.
    auto *footprintCard = makeCollapsibleCard(
        QStringLiteral("what leaves this host"), m_cloudFootprint,
        QStringLiteral("read-only - no credential is read or stored - nothing "
                       "is ever started or stopped"),
        view);

    m_cloudShare = new QLabel(cloudShareNote(), view);
    m_cloudShare->setObjectName(QStringLiteral("ddCloudShare"));
    m_cloudShare->setFont(monoFont(9));
    m_cloudShare->setWordWrap(true);
    m_cloudShare->setMinimumWidth(1);

    // --- ACCOUNT: what the account is, what is in it, beside this host.
    accountPage.second->addLayout(tiles);
    accountPage.second->addWidget(accountBanner);
    accountPage.second->addLayout(fleetHead);
    accountPage.second->addLayout(fleetTop);
    accountPage.second->addWidget(instancesCard);
    accountPage.second->addWidget(detailCard);
    accountPage.second->addWidget(m_cloudFleetNote);
    accountPage.second->addWidget(capacityCard);
    accountPage.second->addWidget(identityBanner);
    accountPage.second->addWidget(hostCard);
    accountPage.second->addStretch(1);

    // --- SPEND: what this box costs, what the provider billed.
    spendPage.second->addWidget(costBanner);
    auto *costRow = new QHBoxLayout;
    costRow->setSpacing(10);
    costRow->addWidget(costCard, 2);
    costRow->addWidget(appCard, 1);
    spendPage.second->addLayout(costRow);
    auto *costDetailRow = new QHBoxLayout;
    costDetailRow->setSpacing(10);
    costDetailRow->addWidget(appChartCard, 1);
    costDetailRow->addWidget(consumersCard, 2);
    spendPage.second->addLayout(costDetailRow);
    spendPage.second->addWidget(spendBanner);
    auto *spendTop = new QHBoxLayout;
    spendTop->setSpacing(10);
    spendTop->addWidget(spendSummaryCard, 2);
    spendTop->addWidget(spendChartCard, 1);
    spendPage.second->addLayout(spendTop);
    auto *spendTables = new QHBoxLayout;
    spendTables->setSpacing(10);
    spendTables->addWidget(spendServicesCard, 1);
    spendTables->addWidget(spendTeamsCard, 1);
    spendPage.second->addLayout(spendTables);
    spendPage.second->addWidget(m_cloudSpendNote);
    spendPage.second->addStretch(1);

    // --- HYGIENE: what is left behind or read once.
    hygienePage.second->addWidget(
        makeCard(QStringLiteral("tag coverage"), m_cloudTags, view, false));
    hygienePage.second->addWidget(footprintCard);
    hygienePage.second->addWidget(m_cloudShare);
    hygienePage.second->addWidget(m_cloudIacSection);
    hygienePage.second->addStretch(1);

    // --- Sub-nav: three tabs, like the Settings section list but horizontal.
    auto *tabs = new QWidget(view);
    auto *tabRow = new QHBoxLayout(tabs);
    tabRow->setContentsMargins(14, 10, 14, 0);
    tabRow->setSpacing(6);
    auto *tabGroup = new QButtonGroup(view);
    tabGroup->setExclusive(true);
    auto *stack = new QStackedWidget(view);
    stack->setObjectName(QStringLiteral("ddCloudPages"));
    stack->addWidget(accountPage.first);
    stack->addWidget(spendPage.first);
    stack->addWidget(hygienePage.first);
    const QStringList tabNames{QStringLiteral("ACCOUNT"), QStringLiteral("SPEND"),
                               QStringLiteral("HYGIENE")};
    for (int i = 0; i < tabNames.size(); ++i) {
        auto *tab = new QPushButton(tabNames.at(i), tabs);
        tab->setObjectName(QStringLiteral("ddCloudTab"));
        tab->setCheckable(true);
        tab->setChecked(i == 0);
        tab->setCursor(Qt::PointingHandCursor);
        tab->setFocusPolicy(Qt::NoFocus);
        tabGroup->addButton(tab, i);
        tabRow->addWidget(tab);
    }
    tabRow->addStretch(1);
    connect(tabGroup, &QButtonGroup::idClicked, stack,
            &QStackedWidget::setCurrentIndex);

    auto *outer = new QVBoxLayout(view);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(tabs);
    outer->addWidget(stack, 1);
    return view;
}

QWidget *DashboardPanel::buildFleetView() {
    auto *view = new QWidget(this);
    auto *content = new QWidget(view);
    content->setObjectName(QStringLiteral("ddScrollContent"));
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 12, 12, 8);
    layout->setSpacing(8);

    // --- Four answers, visible before any table is read: how many peers
    // answered, which one is hottest, which one is closest to running out of
    // memory, and how many are simply gone.
    m_fleetTilePeers = new QLabel(QStringLiteral("--"), view);
    m_fleetTilePeers->setObjectName(QStringLiteral("ddFleetTilePeers"));
    m_fleetTileCpu = new QLabel(QStringLiteral("--"), view);
    m_fleetTileCpu->setObjectName(QStringLiteral("ddFleetTileCpu"));
    m_fleetTileMem = new QLabel(QStringLiteral("--"), view);
    m_fleetTileMem->setObjectName(QStringLiteral("ddFleetTileMem"));
    m_fleetTileDown = new QLabel(QStringLiteral("--"), view);
    m_fleetTileDown->setObjectName(QStringLiteral("ddFleetTileDown"));

    auto *tiles = new QHBoxLayout();
    tiles->setSpacing(10);
    tiles->addWidget(makeTile(QStringLiteral("PEERS"), m_fleetTilePeers,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("WORST CPU"), m_fleetTileCpu,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("LOWEST MEM"), m_fleetTileMem,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("DOWN"), m_fleetTileDown, nullptr,
                              view), 1);
    layout->addLayout(tiles);

    // --- The one-line verdict, then what the polling actually costs and what
    // it deliberately does not carry.
    m_fleetSummary = new QLabel(fleetSummaryText(m_fleet,
                                                 QDateTime::currentMSecsSinceEpoch()),
                                view);
    m_fleetSummary->setObjectName(QStringLiteral("ddFleetSummary"));
    m_fleetSummary->setFont(monoFont(11));
    m_fleetSummary->setWordWrap(true);
    m_fleetSummary->setMinimumWidth(1);

    m_fleetNote = new QLabel(fleetNoteText(m_fleet), view);
    m_fleetNote->setObjectName(QStringLiteral("ddFleetNote"));
    m_fleetNote->setFont(monoFont(10));
    m_fleetNote->setWordWrap(true);
    m_fleetNote->setMinimumWidth(1);

    layout->addWidget(makeBanner(QStringLiteral("FLEET"), ui_theme::accent(),
                                 view));
    auto *summaryRow = new QHBoxLayout;
    summaryRow->setSpacing(10);
    summaryRow->addWidget(
        makeCard(QStringLiteral("summary"), m_fleetSummary, view), 1);
    summaryRow->addWidget(
        makeCard(QStringLiteral("what is polled"), m_fleetNote, view), 1);
    layout->addLayout(summaryRow);

    // --- The rows: this machine first (netdata's mirrored_hosts includes
    // itself), then every peer exactly as [fleet] peers= spelled it.
    m_chartFleet = new TimeseriesChart(view);
    m_chartFleet->setObjectName(QStringLiteral("ddFleetChart"));
    m_chartFleet->setUnit(QStringLiteral("Percent"));
    m_chartFleet->setSeriesName(QStringLiteral("crowsnest.fleet.worst_cpu"));

    // --- What the fleet is made of: every distinct key=value in [fleet]
    // labels.<name>. Picking one is how "how many prod boxes are down" becomes
    // one selection instead of reading rows.
    m_fleetFilter = new QComboBox(view);
    m_fleetFilter->setObjectName(QStringLiteral("ddFleetFilter"));
    m_fleetFilter->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    m_fleetFilter->setMinimumWidth(220);
    m_fleetFilter->setFocusPolicy(Qt::NoFocus);
    m_fleetFilter->setToolTip(
        QStringLiteral("show only the peers carrying this label"));
    connect(m_fleetFilter, &QComboBox::currentIndexChanged, this,
            [this](int index) {
                if (m_fleetFilter == nullptr || index < 0) {
                    return;
                }
                m_fleetFilterValue =
                    m_fleetFilter->itemData(index).toString();
                updateFleetPanel();
            });
    auto *filterRow = new QHBoxLayout;
    filterRow->setContentsMargins(0, 0, 0, 0);
    filterRow->setSpacing(6);
    // M163: group by one label key. The filter answers "show me prod"; this
    // answers "how is the fleet split", which is the question a fleet page is
    // opened with once there is more than one team.
    m_fleetGroup = new QComboBox(view);
    m_fleetGroup->setObjectName(QStringLiteral("ddFleetGroup"));
    m_fleetGroup->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    m_fleetGroup->setMinimumWidth(160);
    m_fleetGroup->setFocusPolicy(Qt::NoFocus);
    m_fleetGroup->setToolTip(
        QStringLiteral("group the peers by one of their labels"));
    connect(m_fleetGroup, &QComboBox::currentIndexChanged, this,
            [this](int index) {
                if (m_fleetGroup == nullptr || index < 0) {
                    return;
                }
                m_fleetGroupKey = m_fleetGroup->itemData(index).toString();
                updateFleetPanel();
            });
    auto *filterLabel = new QLabel(QStringLiteral("FILTER"), view);
    filterLabel->setObjectName(QStringLiteral("ddFleetFilterLabel"));
    filterLabel->setFont(monoFont(10, true));
    filterRow->addWidget(filterLabel);
    filterRow->addWidget(m_fleetFilter, 0);
    auto *groupLabel = new QLabel(QStringLiteral("GROUP BY"), view);
    groupLabel->setObjectName(QStringLiteral("ddFleetFilterLabel"));
    groupLabel->setFont(monoFont(10, true));
    filterRow->addSpacing(10);
    filterRow->addWidget(groupLabel);
    filterRow->addWidget(m_fleetGroup, 0);
    filterRow->addStretch(1);

    m_fleetTable = new QTreeWidget(view);
    m_fleetTable->setObjectName(QStringLiteral("ddFleetTable"));
    m_fleetTable->setColumnCount(7);
    m_fleetTable->setHeaderLabels({QStringLiteral("NAME"),
                                   QStringLiteral("CPU %"),
                                   QStringLiteral("MEM AVL"),
                                   QStringLiteral("LOAD"),
                                   QStringLiteral("AGE"),
                                   QStringLiteral("STATE"),
                                   QStringLiteral("LABELS")});
    m_fleetTable->setRootIsDecorated(false);
    m_fleetTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_fleetTable->setFocusPolicy(Qt::NoFocus);
    m_fleetTable->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int column = 1; column < 7; ++column) {
        m_fleetTable->header()->setSectionResizeMode(
            column, QHeaderView::ResizeToContents);
    }
    connect(m_fleetTable, &QTreeWidget::currentItemChanged, this,
            [this](QTreeWidgetItem *current, QTreeWidgetItem *) {
                if (current == nullptr) {
                    return;
                }
                m_fleetSelected = current->data(0, Qt::UserRole).toInt();
                updateFleetDetail();
            });

    m_fleetDetail = new QLabel(QStringLiteral("--"), view);
    m_fleetDetail->setObjectName(QStringLiteral("ddFleetDetail"));
    m_fleetDetail->setFont(monoFont(10));
    m_fleetDetail->setWordWrap(true);
    m_fleetDetail->setMinimumWidth(1);

    layout->addWidget(makeBanner(QStringLiteral("PEERS"),
                                 ui_theme::banner(), view));
    layout->addLayout(filterRow);
    layout->addWidget(makeChartCard(QStringLiteral("worst peer CPU (%)"),
                                    m_chartFleet, view));
    layout->addWidget(
        makeCard(QStringLiteral("machines"), m_fleetTable, view, false));
    layout->addWidget(
        makeCard(QStringLiteral("selected"), m_fleetDetail, view, false));

    // --- What this machine publishes, and the switch that changes it. A
    // token-less LAN bind is refused by the same resolver the /metrics
    // endpoint uses, so the sentence is the truth, not a promise.
    m_fleetShare = new QLabel(fleetShareText(m_fleet), view);
    m_fleetShare->setObjectName(QStringLiteral("ddFleetShare"));
    m_fleetShare->setFont(monoFont(9));
    m_fleetShare->setWordWrap(true);
    m_fleetShare->setMinimumWidth(1);
    layout->addWidget(makeBanner(QStringLiteral("SHARING"),
                                 ui_theme::warn(), view));
    layout->addWidget(makeCard(QStringLiteral("what peers can read"),
                               m_fleetShare, view));

    auto *scroll = new QScrollArea(view);
    scroll->setObjectName(QStringLiteral("ddScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setWidget(content);
    content->setAttribute(Qt::WA_StyledBackground, true);
    auto *outer = new QVBoxLayout(view);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(scroll);
    return view;
}

QWidget *DashboardPanel::buildTeamView() {
    auto *view = new QWidget(this);
    auto *content = new QWidget(view);
    content->setObjectName(QStringLiteral("ddScrollContent"));
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 12, 12, 8);
    layout->setSpacing(8);

    // --- The four numbers the browser dashboard leads with, computed with this
    // machine removed: the window is not a member of the fleet it watches.
    m_teamTileMachines = new QLabel(QStringLiteral("--"), view);
    m_teamTileMachines->setObjectName(QStringLiteral("ddTeamTileMachines"));
    m_teamTileOnline = new QLabel(QStringLiteral("--"), view);
    m_teamTileOnline->setObjectName(QStringLiteral("ddTeamTileOnline"));
    m_teamTileSilent = new QLabel(QStringLiteral("--"), view);
    m_teamTileSilent->setObjectName(QStringLiteral("ddTeamTileSilent"));
    m_teamTileRelay = new QLabel(QStringLiteral("--"), view);
    m_teamTileRelay->setObjectName(QStringLiteral("ddTeamTileRelay"));

    auto *tiles = new QHBoxLayout();
    tiles->setSpacing(10);
    tiles->addWidget(makeTile(QStringLiteral("MACHINES"), m_teamTileMachines,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("REPORTING"), m_teamTileOnline,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("SILENT"), m_teamTileSilent,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("RELAY"), m_teamTileRelay,
                              nullptr, view), 1);
    layout->addLayout(tiles);

    // --- The verdict and the read this page makes, in the two shapes the rest
    // of the console already uses.
    m_teamSummary = new QLabel(teamLinkText(m_team, 0), view);
    m_teamSummary->setObjectName(QStringLiteral("ddTeamSummary"));
    m_teamSummary->setFont(monoFont(11));
    m_teamSummary->setWordWrap(true);
    m_teamSummary->setMinimumWidth(1);

    m_teamNote = new QLabel(teamNoteText(m_team), view);
    m_teamNote->setObjectName(QStringLiteral("ddTeamNote"));
    m_teamNote->setFont(monoFont(10));
    m_teamNote->setWordWrap(true);
    m_teamNote->setMinimumWidth(1);

    layout->addWidget(makeBanner(QStringLiteral("TEAM"),
                                 ui_theme::accent(), view));
    // Full width each, in reading order: a wrapped label in a 50% card gets
    // the row's height rather than its own, and the longer of the two clipped
    // its last line (the "what is read" card lost "or environment").
    layout->addWidget(makeCard(QStringLiteral("summary"), m_teamSummary, view));
    layout->addWidget(makeCard(QStringLiteral("what is read"), m_teamNote,
                               view));

    // The label census gets its own full-width line.
    m_teamLabels = new QLabel(QStringLiteral("--"), view);
    m_teamLabels->setObjectName(QStringLiteral("ddTeamLabels"));
    m_teamLabels->setFont(monoFont(10));
    m_teamLabels->setWordWrap(true);
    m_teamLabels->setMinimumWidth(1);
    layout->addWidget(m_teamLabels);

    // --- Every machine the relay lists, this one first and marked, exactly
    // like the Fleet page (netdata's mirrored_hosts includes itself).
    m_teamFilter = new QComboBox(view);
    m_teamFilter->setObjectName(QStringLiteral("ddTeamFilter"));
    m_teamFilter->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    m_teamFilter->setMinimumWidth(220);
    m_teamFilter->setFocusPolicy(Qt::NoFocus);
    m_teamFilter->setToolTip(
        QStringLiteral("show only the relay's machines carrying this label"));
    connect(m_teamFilter, &QComboBox::currentIndexChanged, this,
            [this](int index) {
                if (m_teamFilter == nullptr || index < 0) {
                    return;
                }
                m_teamFilterValue = m_teamFilter->itemData(index).toString();
                // Re-applying the snapshot is the one code path that renders
                // the table, so a filter change cannot drift from a poll.
                setTeamStatus(m_team);
            });
    auto *teamFilterRow = new QHBoxLayout;
    teamFilterRow->setContentsMargins(0, 0, 0, 0);
    teamFilterRow->setSpacing(6);
    auto *teamFilterLabel = new QLabel(QStringLiteral("FILTER"), view);
    teamFilterLabel->setObjectName(QStringLiteral("ddTeamFilterLabel"));
    teamFilterLabel->setFont(monoFont(10, true));
    teamFilterRow->addWidget(teamFilterLabel);
    teamFilterRow->addWidget(m_teamFilter, 0);

    // M169: grouping by one authored label, the same row the Fleet page has.
    auto *teamGroupLabel = new QLabel(QStringLiteral("GROUP BY"), view);
    teamGroupLabel->setObjectName(QStringLiteral("ddTeamFilterLabel"));
    teamGroupLabel->setFont(monoFont(10, true));
    m_teamGroup = new QComboBox(view);
    m_teamGroup->setObjectName(QStringLiteral("ddTeamGroup"));
    m_teamGroup->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    m_teamGroup->setMinimumWidth(140);
    m_teamGroup->setFocusPolicy(Qt::NoFocus);
    m_teamGroup->setToolTip(
        QStringLiteral("put this machine's label groups under their own rows"));
    connect(m_teamGroup, &QComboBox::currentIndexChanged, this,
            [this](int index) {
                if (m_teamGroup == nullptr || index < 0) {
                    return;
                }
                const QString key = m_teamGroup->itemData(index).toString();
                if (key == m_teamGroupKey) {
                    return;
                }
                m_teamGroupKey = key;
                emit teamGroupChanged(key);
                setTeamStatus(m_team);
            });
    teamFilterRow->addSpacing(10);
    teamFilterRow->addWidget(teamGroupLabel);
    teamFilterRow->addWidget(m_teamGroup, 0);
    teamFilterRow->addStretch(1);

    // M169: silence every machine carrying a label, from the page that shows
    // them. Two presses, like CLOSE: one label can cover the whole fleet.
    auto *labelSilenceRow = new QHBoxLayout;
    labelSilenceRow->setContentsMargins(0, 0, 0, 0);
    labelSilenceRow->setSpacing(6);
    auto *labelSilenceCaption = new QLabel(QStringLiteral("SILENCE LABEL"),
                                           view);
    labelSilenceCaption->setObjectName(
        QStringLiteral("ddTeamFilterLabel"));
    labelSilenceCaption->setFont(monoFont(10, true));
    m_teamSilenceMatcher = new QComboBox(view);
    m_teamSilenceMatcher->setObjectName(
        QStringLiteral("ddTeamSilenceLabelMatcher"));
    m_teamSilenceMatcher->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    m_teamSilenceMatcher->setMinimumWidth(180);
    m_teamSilenceMatcher->setFocusPolicy(Qt::NoFocus);
    m_teamSilenceMatcher->setToolTip(QStringLiteral(
        "one key=value pair; the relay mutes every machine carrying it"));
    m_teamSilenceLabel =
        new QPushButton(QStringLiteral("SILENCE 30M"), view);
    m_teamSilenceLabel->setObjectName(QStringLiteral("ddTeamSilenceLabel"));
    m_teamSilenceLabel->setFocusPolicy(Qt::NoFocus);
    m_teamLabelSilenceStatus =
        new QLabel(teamActionsGateText(m_team), view);
    m_teamLabelSilenceStatus->setObjectName(
        QStringLiteral("ddTeamLabelSilenceStatus"));
    m_teamLabelSilenceStatus->setFont(monoFont(9));
    m_teamLabelSilenceStatus->setWordWrap(true);
    m_teamLabelSilenceStatus->setMinimumWidth(1);
    labelSilenceRow->addWidget(labelSilenceCaption);
    labelSilenceRow->addWidget(m_teamSilenceMatcher, 0);
    labelSilenceRow->addWidget(m_teamSilenceLabel, 0);
    labelSilenceRow->addWidget(m_teamLabelSilenceStatus, 1);
    connect(m_teamSilenceLabel, &QPushButton::clicked, this, [this]() {
        if (!teamActionsAllowed() || m_teamSilenceMatcher == nullptr) {
            return;
        }
        const QString matcher = m_teamSilenceMatcher->currentData().toString();
        if (matcher.isEmpty()) {
            return;
        }
        if (!m_teamLabelSilenceArmed) {
            m_teamLabelSilenceArmed = true;
            m_teamSilenceLabel->setText(QStringLiteral("PRESS AGAIN: %1")
                                            .arg(matcher));
            if (m_teamLabelSilenceStatus != nullptr) {
                m_teamLabelSilenceStatus->setText(
                    QStringLiteral("press again to mute every machine labelled "
                                   "%1 for 30m - the relay can expire it later")
                        .arg(matcher));
            }
            if (m_teamCloseTimer != nullptr) {
                m_teamCloseTimer->start();
            }
            return;
        }
        m_teamLabelSilenceArmed = false;
        m_teamSilenceLabel->setText(QStringLiteral("SILENCE 30M"));
        if (m_teamLabelSilenceStatus != nullptr) {
            m_teamLabelSilenceStatus->setText(
                QStringLiteral("silencing %1 for 30m ...").arg(matcher));
        }
        emit teamLabelSilenceRequested(matcher, 30);
    });

    m_teamTable = new QTreeWidget(view);
    m_teamTable->setObjectName(QStringLiteral("ddTeamTable"));
    m_teamTable->setColumnCount(8);
    // Labels right after the name: who a machine is comes before how it is
    // doing, and the last column is the first one a narrow window clips.
    m_teamTable->setHeaderLabels({QStringLiteral("NAME"),
                                  QStringLiteral("LABELS"),
                                  QStringLiteral("STATE"),
                                  QStringLiteral("CPU %"),
                                  QStringLiteral("MEM AVL"),
                                  QStringLiteral("LOAD"),
                                  QStringLiteral("LAST SEEN"),
                                  QStringLiteral("SOURCE")});
    m_teamTable->setRootIsDecorated(false);
    m_teamTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_teamTable->setFocusPolicy(Qt::NoFocus);
    m_teamTable->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int column = 1; column < 8; ++column) {
        m_teamTable->header()->setSectionResizeMode(
            column, QHeaderView::ResizeToContents);
    }
    connect(m_teamTable, &QTreeWidget::currentItemChanged, this,
            [this](QTreeWidgetItem *current, QTreeWidgetItem *) {
                if (current == nullptr) {
                    return;
                }
                m_teamSelectedId = current->data(0, Qt::UserRole).toString();
                updateTeamDetail();
            });

    m_teamDetail = new QLabel(QStringLiteral("--"), view);
    m_teamDetail->setObjectName(QStringLiteral("ddTeamDetail"));
    m_teamDetail->setFont(monoFont(10));
    m_teamDetail->setWordWrap(true);
    m_teamDetail->setMinimumWidth(1);

    layout->addWidget(makeBanner(QStringLiteral("MACHINES"),
                                 ui_theme::banner(), view));
    layout->addLayout(teamFilterRow);
    layout->addWidget(makeCard(QStringLiteral("the relay's fleet"),
                               m_teamTable, view, false));
    layout->addWidget(makeCard(QStringLiteral("selected"), m_teamDetail, view,
                               false));
    layout->addLayout(labelSilenceRow);

    // --- M152: the relay's incident queue, the three verbs, and the sentence
    // that says why a verb is unavailable. The buttons are never disabled with
    // silence as the explanation.
    layout->addWidget(makeBanner(QStringLiteral("INCIDENTS"),
                                 ui_theme::accent(), view));
    auto *incidentBox = new QWidget(view);
    auto *incidentLayout = new QVBoxLayout(incidentBox);
    incidentLayout->setContentsMargins(0, 0, 0, 0);
    incidentLayout->setSpacing(6);

    m_teamIncidentSummary =
        new QLabel(teamIncidentSummaryText(m_team), incidentBox);
    m_teamIncidentSummary->setObjectName(
        QStringLiteral("ddTeamIncidentSummary"));
    m_teamIncidentSummary->setFont(monoFont(10));
    m_teamIncidentSummary->setWordWrap(true);
    m_teamIncidentSummary->setMinimumWidth(1);
    incidentLayout->addWidget(m_teamIncidentSummary);

    m_teamIncidentTable = new QTreeWidget(incidentBox);
    m_teamIncidentTable->setObjectName(QStringLiteral("ddTeamIncidentTable"));
    m_teamIncidentTable->setColumnCount(6);
    m_teamIncidentTable->setHeaderLabels(
        {QStringLiteral("SEVERITY"), QStringLiteral("TITLE"),
         QStringLiteral("MACHINE"), QStringLiteral("STATE"),
         QStringLiteral("AGE"), QStringLiteral("OWNER")});
    m_teamIncidentTable->setRootIsDecorated(false);
    m_teamIncidentTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_teamIncidentTable->setFocusPolicy(Qt::NoFocus);
    m_teamIncidentTable->header()->setSectionResizeMode(1,
                                                        QHeaderView::Stretch);
    for (int column = 0; column < 6; ++column) {
        if (column != 1) {
            m_teamIncidentTable->header()->setSectionResizeMode(
                column, QHeaderView::ResizeToContents);
        }
    }
    connect(m_teamIncidentTable, &QTreeWidget::currentItemChanged, this,
            [this](QTreeWidgetItem *current, QTreeWidgetItem *) {
                m_teamSelectedIncidentId =
                    current == nullptr
                        ? QString()
                        : current->data(0, Qt::UserRole).toString();
                if (current != nullptr && m_teamCloseArmedId
                    != m_teamSelectedIncidentId) {
                    clearTeamClose();
                }
                updateTeamActions();
            });
    incidentLayout->addWidget(m_teamIncidentTable);

    m_teamIncidentDetail = new QLabel(QStringLiteral("--"), incidentBox);
    m_teamIncidentDetail->setObjectName(
        QStringLiteral("ddTeamIncidentDetail"));
    m_teamIncidentDetail->setFont(monoFont(10));
    m_teamIncidentDetail->setWordWrap(true);
    m_teamIncidentDetail->setMinimumWidth(1);
    incidentLayout->addWidget(m_teamIncidentDetail);

    auto *actionRow = new QHBoxLayout();
    actionRow->setSpacing(6);
    m_teamAck = new QPushButton(QStringLiteral("ACK"), incidentBox);
    m_teamAck->setObjectName(QStringLiteral("ddTeamAck"));
    m_teamClose = new QPushButton(QStringLiteral("CLOSE"), incidentBox);
    m_teamClose->setObjectName(QStringLiteral("ddTeamClose"));
    m_teamSilence = new QPushButton(QStringLiteral("SILENCE 30M"),
                                    incidentBox);
    m_teamSilence->setObjectName(QStringLiteral("ddTeamSilence"));
    for (QPushButton *button : {m_teamAck, m_teamClose, m_teamSilence}) {
        button->setFocusPolicy(Qt::NoFocus);
    }
    actionRow->addWidget(m_teamAck);
    actionRow->addWidget(m_teamClose);
    actionRow->addWidget(m_teamSilence);
    actionRow->addStretch(1);
    incidentLayout->addLayout(actionRow);

    m_teamActionStatus = new QLabel(teamActionsGateText(m_team), incidentBox);
    m_teamActionStatus->setObjectName(QStringLiteral("ddTeamActionStatus"));
    m_teamActionStatus->setFont(monoFont(9));
    m_teamActionStatus->setWordWrap(true);
    m_teamActionStatus->setMinimumWidth(1);
    incidentLayout->addWidget(m_teamActionStatus);

    m_teamCloseTimer = new QTimer(this);
    m_teamCloseTimer->setSingleShot(true);
    m_teamCloseTimer->setInterval(4000);
    connect(m_teamCloseTimer, &QTimer::timeout, this,
            [this]() { clearTeamClose(); });

    connect(m_teamAck, &QPushButton::clicked, this, [this]() {
        const TeamIncident *incident =
            teamIncidentById(m_teamSelectedIncidentId);
        if (incident == nullptr || !teamActionsAllowed()
            || m_teamPending.contains(incident->id)) {
            return;
        }
        m_teamPending.insert(incident->id, QStringLiteral("ack"));
        m_teamActionStatus->setText(QStringLiteral("acknowledging %1 ...")
                                        .arg(incident->title));
        emit teamAckRequested(*incident);
        renderTeamIncidents();
    });
    connect(m_teamClose, &QPushButton::clicked, this, [this]() {
        const TeamIncident *incident =
            teamIncidentById(m_teamSelectedIncidentId);
        if (incident == nullptr || !teamActionsAllowed()
            || m_teamPending.contains(incident->id)) {
            return;
        }
        if (m_teamCloseArmedId != incident->id) {
            armTeamClose(*incident);
            return;
        }
        clearTeamClose();
        m_teamPending.insert(incident->id, QStringLiteral("close"));
        m_teamActionStatus->setText(QStringLiteral("closing %1 ...")
                                        .arg(incident->title));
        emit teamCloseRequested(*incident);
        renderTeamIncidents();
    });
    connect(m_teamSilence, &QPushButton::clicked, this, [this]() {
        const TeamIncident *incident =
            teamIncidentById(m_teamSelectedIncidentId);
        if (incident == nullptr || !teamActionsAllowed()) {
            return;
        }
        m_teamActionStatus->setText(
            QStringLiteral("silencing %1 for 30m ...").arg(incident->title));
        emit teamSilenceRequested(*incident, 30);
    });

    layout->addWidget(makeCard(QStringLiteral("the relay's queue"),
                               incidentBox, view));

    // --- M177: the relay's own checks. Read-only: the browser dashboard owns
    // authoring; this page is where "is the service up" is watched all day.
    layout->addWidget(makeBanner(QStringLiteral("CHECKS"),
                                 ui_theme::banner(), view));
    m_teamChecksSummary =
        new QLabel(teamCheckSummaryText(m_team), view);
    m_teamChecksSummary->setObjectName(
        QStringLiteral("ddTeamChecksSummary"));
    m_teamChecksSummary->setFont(monoFont(10));
    m_teamChecksSummary->setWordWrap(true);
    m_teamChecksSummary->setMinimumWidth(1);
    layout->addWidget(m_teamChecksSummary);

    m_teamChecksTable = new QTreeWidget(view);
    m_teamChecksTable->setObjectName(QStringLiteral("ddTeamChecksTable"));
    m_teamChecksTable->setColumnCount(7);
    m_teamChecksTable->setHeaderLabels(
        {QStringLiteral("CHECK"), QStringLiteral("KIND"),
         QStringLiteral("STATE"), QStringLiteral("TARGET"),
         QStringLiteral("LAST RUN"), QStringLiteral("LATENCY"),
         QStringLiteral("CERT")});
    m_teamChecksTable->setRootIsDecorated(false);
    m_teamChecksTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_teamChecksTable->setFocusPolicy(Qt::NoFocus);
    m_teamChecksTable->header()->setSectionResizeMode(3, QHeaderView::Stretch);
    for (int column = 0; column < 7; ++column) {
        if (column != 3) {
            m_teamChecksTable->header()->setSectionResizeMode(
                column, QHeaderView::ResizeToContents);
        }
    }
    connect(m_teamChecksTable, &QTreeWidget::currentItemChanged, this,
            [this](QTreeWidgetItem *current, QTreeWidgetItem *) {
                m_teamSelectedCheckId = current == nullptr
                    ? QString()
                    : current->data(0, Qt::UserRole).toString();
                const TeamCheck *check = nullptr;
                for (const TeamCheck &candidate : m_team.checks) {
                    if (candidate.id == m_teamSelectedCheckId) {
                        check = &candidate;
                        break;
                    }
                }
                if (m_teamChecksDetail != nullptr) {
                    m_teamChecksDetail->setText(
                        check == nullptr
                            ? QStringLiteral(
                                  "select a check for its interval, labels and "
                                  "last error")
                            : teamCheckDetailText(m_team, *check));
                }
            });
    layout->addWidget(makeCard(QStringLiteral("the relay's probes"),
                               m_teamChecksTable, view, false));

    m_teamChecksDetail = new QLabel(
        QStringLiteral("select a check for its interval, labels and last error"),
        view);
    m_teamChecksDetail->setObjectName(
        QStringLiteral("ddTeamChecksDetail"));
    m_teamChecksDetail->setFont(monoFont(10));
    m_teamChecksDetail->setWordWrap(true);
    m_teamChecksDetail->setMinimumWidth(1);
    layout->addWidget(makeCard(QStringLiteral("selected check"),
                               m_teamChecksDetail, view, false));

    // --- Status page preview: what a customer would see at /status/<token>.
    // The token is configuration; without it the section does not exist.
    m_teamStatusSection = new QWidget(view);
    auto *statusLayout = new QVBoxLayout(m_teamStatusSection);
    statusLayout->setContentsMargins(0, 0, 0, 0);
    statusLayout->setSpacing(8);
    statusLayout->addWidget(makeBanner(QStringLiteral("STATUS PAGE"),
                                       ui_theme::accent(),
                                       m_teamStatusSection));
    m_teamStatusPage = new QLabel(m_teamStatusSection);
    m_teamStatusPage->setObjectName(QStringLiteral("ddTeamStatusPage"));
    m_teamStatusPage->setFont(monoFont(10));
    m_teamStatusPage->setWordWrap(true);
    m_teamStatusPage->setMinimumWidth(1);
    statusLayout->addWidget(
        makeCard(QStringLiteral("the customer view"), m_teamStatusPage,
                 m_teamStatusSection));
    m_teamStatusSection->setVisible(false);
    layout->addWidget(m_teamStatusSection);

    auto *scroll = new QScrollArea(view);
    scroll->setObjectName(QStringLiteral("ddScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setWidget(content);
    content->setAttribute(Qt::WA_StyledBackground, true);
    auto *outer = new QVBoxLayout(view);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(scroll);
    return view;
}

QWidget *DashboardPanel::buildCostView() {
    auto *view = new QWidget(this);
    auto *content = new QWidget(view);
    content->setObjectName(QStringLiteral("ddScrollContent"));
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 12, 12, 8);
    layout->setSpacing(8);

    // --- Estimate tiles; the efficiency pair is OpenCost's TotalEfficiency
    // (usage/request) and reads "--" until metrics.k8s.io reports usage.
    m_costTileMonthly = new QLabel(QStringLiteral("--"), view);
    m_costTileMonthly->setObjectName(QStringLiteral("ddCostTileMonthly"));
    m_costTileHourly = new QLabel(QStringLiteral("--"), view);
    m_costTileHourly->setObjectName(QStringLiteral("ddCostTileHourly"));
    m_costTileCpuEff = new QLabel(QStringLiteral("--"), view);
    m_costTileCpuEff->setObjectName(QStringLiteral("ddCostTileCpuEff"));
    m_costTileMemEff = new QLabel(QStringLiteral("--"), view);
    m_costTileMemEff->setObjectName(QStringLiteral("ddCostTileMemEff"));

    auto *tiles = new QHBoxLayout();
    tiles->setSpacing(10);
    tiles->addWidget(makeTile(QStringLiteral("MONTHLY"), m_costTileMonthly,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("HOURLY"), m_costTileHourly,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("CPU EFF"), m_costTileCpuEff,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("MEM EFF"), m_costTileMemEff,
                              nullptr, view), 1);
    layout->addLayout(tiles);

    // --- Allocation card: estimate + the exact rates applied + request
    // coverage warnings (OpenCost CPUHourlyCost / RAMGBHourlyCost model).
    m_costSummary = new QLabel(QStringLiteral("--"), view);
    m_costSummary->setObjectName(QStringLiteral("ddCostSummary"));
    m_costSummary->setFont(monoFont(10));
    m_costSummary->setTextFormat(Qt::RichText);
    m_costSummary->setWordWrap(false);

    layout->addWidget(makeBanner(QStringLiteral("COST ALLOCATION"),
        ui_theme::accent(), view));
    layout->addWidget(makeCard(QStringLiteral("requests-based allocation"),
                               m_costSummary, view));

    // --- Right-sizing card: usage vs requests and the priced headroom.
    m_costWarnings = new QLabel(QStringLiteral("--"), view);
    m_costWarnings->setObjectName(QStringLiteral("ddCostWarnings"));
    m_costWarnings->setFont(monoFont(10));
    m_costWarnings->setTextFormat(Qt::RichText);
    m_costWarnings->setWordWrap(true);

    layout->addWidget(makeBanner(QStringLiteral("RIGHT-SIZING"),
        ui_theme::warn(), view));
    layout->addWidget(makeCard(QStringLiteral("usage vs requests"),
                               m_costWarnings, view));

    // --- Per-pod recommendations (OpenCost's right-sizing surface: a
    // request at measured usage x buffer, and the headroom it frees).
    m_costRightSizing = new QTreeWidget(view);
    m_costRightSizing->setObjectName(QStringLiteral("ddCostRightSizing"));
    m_costRightSizing->setColumnCount(3);
    m_costRightSizing->setHeaderLabels({QStringLiteral("Pod"),
                                        QStringLiteral("Recommendation"),
                                        QStringLiteral("$/month")});
    m_costRightSizing->setRootIsDecorated(false);
    m_costRightSizing->setSelectionMode(QAbstractItemView::NoSelection);
    m_costRightSizing->setFocusPolicy(Qt::NoFocus);
    m_costRightSizing->header()->setSectionResizeMode(0,
                                                      QHeaderView::ResizeToContents);
    m_costRightSizing->header()->setSectionResizeMode(1,
                                                      QHeaderView::Stretch);
    m_costRightSizing->header()->setSectionResizeMode(
        2, QHeaderView::ResizeToContents);
    layout->addWidget(makeCard(QStringLiteral("per-pod suggestions"),
                               m_costRightSizing, view));

    // --- Estimate history (Crowsnest-own: OpenCost's monthlyCost recomputed
    // per poll from the live request set).
    m_chartCost = new TimeseriesChart(view);
    m_chartCost->setObjectName(QStringLiteral("ddCostChart"));
    m_chartCost->setUnit(QStringLiteral("$/month"));
    m_chartCost->setSeriesName(QStringLiteral("crowsnest.cost.monthly"));

    layout->addWidget(makeBanner(QStringLiteral("COST OVER TIME"),
        ui_theme::banner(), view));
    layout->addWidget(makeChartCard(QStringLiteral("estimated monthly cost"),
                                    m_chartCost, view));

    // --- Allocation breakdown tables, with each row's share of the total.
    auto *tables = new QHBoxLayout;
    tables->setSpacing(10);

    m_costNamespaces = new QTreeWidget(view);
    m_costNamespaces->setObjectName(QStringLiteral("ddCostNamespaces"));
    m_costNamespaces->setColumnCount(3);
    m_costNamespaces->setHeaderLabels({QStringLiteral("Namespace"),
                                       QStringLiteral("$/month"),
                                       QStringLiteral("share")});
    m_costNamespaces->setRootIsDecorated(false);
    m_costNamespaces->setSelectionMode(QAbstractItemView::NoSelection);
    m_costNamespaces->setFocusPolicy(Qt::NoFocus);
    m_costNamespaces->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_costNamespaces->header()->setSectionResizeMode(
        1, QHeaderView::ResizeToContents);
    m_costNamespaces->header()->setSectionResizeMode(
        2, QHeaderView::ResizeToContents);
    tables->addWidget(
        makeCard(QStringLiteral("BY NAMESPACE"), m_costNamespaces, view), 1);

    m_costWorkloads = new QTreeWidget(view);
    m_costWorkloads->setObjectName(QStringLiteral("ddCostWorkloads"));
    m_costWorkloads->setColumnCount(3);
    m_costWorkloads->setHeaderLabels({QStringLiteral("Workload"),
                                      QStringLiteral("$/month"),
                                      QStringLiteral("share")});
    m_costWorkloads->setRootIsDecorated(false);
    m_costWorkloads->setSelectionMode(QAbstractItemView::NoSelection);
    m_costWorkloads->setFocusPolicy(Qt::NoFocus);
    m_costWorkloads->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_costWorkloads->header()->setSectionResizeMode(
        1, QHeaderView::ResizeToContents);
    m_costWorkloads->header()->setSectionResizeMode(
        2, QHeaderView::ResizeToContents);
    tables->addWidget(
        makeCard(QStringLiteral("TOP WORKLOADS"), m_costWorkloads, view), 1);

    layout->addWidget(makeBanner(QStringLiteral("WORKLOAD BREAKDOWN"),
        ui_theme::warn(), view));
    layout->addLayout(tables, 2);

    // Fit the viewport width: width-only clamps (heights stay natural).
    m_costSummary->setMinimumWidth(1);
    m_costWarnings->setMinimumWidth(1);

    auto *scroll = new QScrollArea(view);
    scroll->setObjectName(QStringLiteral("ddScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setWidget(content);
    content->setAttribute(Qt::WA_StyledBackground, true);
    auto *outer = new QVBoxLayout(view);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(scroll);
    return view;
}

QWidget *DashboardPanel::buildDisksView() {
    auto *view = new QWidget(this);
    auto *content = new QWidget(view);
    content->setObjectName(QStringLiteral("ddScrollContent"));
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 12, 12, 8);
    layout->setSpacing(8);

    // --- I/O fleet tiles; PSI tile is n/a off Linux like the card.
    m_diskTileRead = new QLabel(QStringLiteral("--"), view);
    m_diskTileRead->setObjectName(QStringLiteral("ddDiskTileRead"));
    m_diskTileWrite = new QLabel(QStringLiteral("--"), view);
    m_diskTileWrite->setObjectName(QStringLiteral("ddDiskTileWrite"));
    m_diskTileUtil = new QLabel(QStringLiteral("--"), view);
    m_diskTileUtil->setObjectName(QStringLiteral("ddDiskTileUtil"));
    m_diskTilePsi = new QLabel(QStringLiteral("--"), view);
    m_diskTilePsi->setObjectName(QStringLiteral("ddDiskTilePsi"));

    auto *tiles = new QHBoxLayout();
    tiles->setSpacing(10);
    tiles->addWidget(makeTile(QStringLiteral("READ KB/S"), m_diskTileRead,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("WRITE KB/S"), m_diskTileWrite,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("UTIL MAX"), m_diskTileUtil,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("PSI SOME"), m_diskTilePsi,
                              nullptr, view), 1);
    layout->addLayout(tiles);

    m_diskSummary = new QLabel(QStringLiteral("--"), view);
    m_diskSummary->setObjectName(QStringLiteral("ddDiskSummary"));
    m_diskSummary->setFont(monoFont(10));
    layout->addWidget(
        makeCard(QStringLiteral("DISK I/O"), m_diskSummary, view));

    m_diskTopNote = new QLabel(QStringLiteral("--"), view);
    m_diskTopNote->setObjectName(QStringLiteral("ddDiskTopNote"));
    m_diskTopNote->setFont(monoFont(10));
    m_diskTopNote->setMinimumWidth(1);
    m_diskTop = new QLabel(QStringLiteral("--"), view);
    m_diskTop->setObjectName(QStringLiteral("ddDiskTop"));
    m_diskTop->setFont(monoFont(10));
    m_diskTop->setMinimumWidth(1);
    auto *diskTopBox = new QWidget(view);
    auto *diskTopLayout = new QVBoxLayout(diskTopBox);
    diskTopLayout->setContentsMargins(0, 0, 0, 0);
    diskTopLayout->setSpacing(4);
    diskTopLayout->addWidget(m_diskTopNote);
    diskTopLayout->addWidget(m_diskTop);

    layout->addWidget(makeBanner(QStringLiteral("TOP DISK"),
        ui_theme::warn(), view));
    layout->addWidget(makeCard(QStringLiteral("processes by block i/o"),
                               diskTopBox, view), 1);

    m_disks = new QTreeWidget(view);
    m_disks->setObjectName(QStringLiteral("ddDisks"));
    m_disks->setColumnCount(7);
    m_disks->setHeaderLabels({QStringLiteral("Device"), QStringLiteral("r/s"),
                              QStringLiteral("w/s"), QStringLiteral("rkB/s"),
                              QStringLiteral("wkB/s"), QStringLiteral("await"),
                              QStringLiteral("%util")});
    m_disks->setRootIsDecorated(false);
    m_disks->setSelectionMode(QAbstractItemView::NoSelection);
    m_disks->setFocusPolicy(Qt::NoFocus);
    m_disks->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int i = 1; i < 7; ++i) {
        m_disks->header()->setSectionResizeMode(i, QHeaderView::ResizeToContents);
    }

    layout->addWidget(makeBanner(QStringLiteral("DEVICES"),
        ui_theme::accent(), view));
    layout->addWidget(
        makeCard(QStringLiteral("DEVICES"), m_disks, view), 2);

    // --- Throughput history (DD agent vocabulary: system.io.rkb_s).
    m_chartIoRw = new TimeseriesChart(view);
    m_chartIoRw->setUnit(QStringLiteral("kB/s"));
    m_chartIoRw->setSeriesName(QStringLiteral("system.io.rkb_s"));
    m_chartIoRw->setSeriesNameB(QStringLiteral("system.io.wkb_s"));

    layout->addWidget(makeBanner(QStringLiteral("READ / WRITE"),
        ui_theme::banner(), view));
    layout->addWidget(makeChartCard(QStringLiteral("disk throughput"),
                                    m_chartIoRw, view));

    // --- Busy-ness history (max %util across devices).
    m_chartIoUtil = new TimeseriesChart(view);
    m_chartIoUtil->setUnit(QStringLiteral("Percent"));
    m_chartIoUtil->setSeriesName(QStringLiteral("system.io.util"));

    layout->addWidget(makeBanner(QStringLiteral("I/O UTILISATION"),
        ui_theme::warn(), view));
    layout->addWidget(makeChartCard(QStringLiteral(
        "busiest device %util"), m_chartIoUtil, view));

    m_diskPressure = new QLabel(QStringLiteral("--"), view);
    m_diskPressure->setObjectName(QStringLiteral("ddDiskPressure"));
    m_diskPressure->setFont(monoFont(10));
    m_diskPressure->setWordWrap(false);
    layout->addWidget(
        makeCard(QStringLiteral("I/O PRESSURE (PSI)"), m_diskPressure, view), 1);

    m_diskPressure->setMinimumWidth(1);

    auto *scroll = new QScrollArea(view);
    scroll->setObjectName(QStringLiteral("ddScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setWidget(content);
    content->setAttribute(Qt::WA_StyledBackground, true);
    auto *outer = new QVBoxLayout(view);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(scroll);
    return view;
}

QWidget *DashboardPanel::buildGpuView() {
    auto *view = new QWidget(this);
    auto *content = new QWidget(view);
    content->setObjectName(QStringLiteral("ddScrollContent"));
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 12, 12, 8);
    layout->setSpacing(8);

    m_gpuTileUtil = new QLabel(QStringLiteral("--"), view);
    m_gpuTileUtil->setObjectName(QStringLiteral("ddGpuTileUtil"));
    m_gpuTileMem = new QLabel(QStringLiteral("--"), view);
    m_gpuTileMem->setObjectName(QStringLiteral("ddGpuTileMem"));
    m_gpuTileTemp = new QLabel(QStringLiteral("--"), view);
    m_gpuTileTemp->setObjectName(QStringLiteral("ddGpuTileTemp"));
    m_gpuTileProcs = new QLabel(QStringLiteral("--"), view);
    m_gpuTileProcs->setObjectName(QStringLiteral("ddGpuTileProcs"));

    auto *tiles = new QHBoxLayout();
    tiles->setSpacing(10);
    tiles->addWidget(makeTile(QStringLiteral("GPU UTIL"), m_gpuTileUtil,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("VRAM USED"), m_gpuTileMem,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("TEMP"), m_gpuTileTemp,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("PROCESSES"), m_gpuTileProcs,
                              nullptr, view), 1);
    layout->addLayout(tiles);

    m_gpuSummary = new QLabel(QStringLiteral("--"), view);
    m_gpuSummary->setObjectName(QStringLiteral("ddGpuSummary"));
    m_gpuSummary->setFont(monoFont(12, true));
    layout->addWidget(makeBanner(QStringLiteral("GPU"),
        ui_theme::accent(), view));
    layout->addWidget(makeCard(QStringLiteral("GPU"), m_gpuSummary, view));

    m_chartGpu = new TimeseriesChart(view);
    m_chartGpu->setUnit(QStringLiteral("Percent"));
    m_chartGpu->setSeriesName(QStringLiteral("crowsnest.gpu.util"));
    layout->addWidget(makeBanner(QStringLiteral("UTILIZATION OVER TIME"),
        ui_theme::banner(), view));
    layout->addWidget(makeChartCard(QStringLiteral("busiest gpu"), m_chartGpu,
                                    view));

    m_gpuDevices = new QLabel(QStringLiteral("--"), view);
    m_gpuDevices->setObjectName(QStringLiteral("ddGpuDevices"));
    m_gpuDevices->setFont(monoFont(10));
    m_gpuDevices->setMinimumWidth(1);
    layout->addWidget(makeBanner(QStringLiteral("DEVICES"),
        ui_theme::warn(), view));
    layout->addWidget(
        makeCard(QStringLiteral("DEVICES"), m_gpuDevices, view), 1);

    m_gpuProcessNote = new QLabel(QStringLiteral("--"), view);
    m_gpuProcessNote->setObjectName(QStringLiteral("ddGpuProcessNote"));
    m_gpuProcessNote->setFont(monoFont(10));
    m_gpuProcessNote->setMinimumWidth(1);

    m_gpuTable = new QTreeWidget(view);
    m_gpuTable->setObjectName(QStringLiteral("ddGpuTable"));
    m_gpuTable->setColumnCount(5);
    m_gpuTable->setHeaderLabels({QStringLiteral("Process"),
                                 QStringLiteral("PID"),
                                 QStringLiteral("GPU %"),
                                 QStringLiteral("MEM"),
                                 QStringLiteral("ENGINES")});
    m_gpuTable->setRootIsDecorated(false);
    m_gpuTable->setSelectionMode(QAbstractItemView::NoSelection);
    m_gpuTable->setFocusPolicy(Qt::NoFocus);
    m_gpuTable->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int i = 1; i < 5; ++i) {
        m_gpuTable->header()->setSectionResizeMode(i,
                                                   QHeaderView::ResizeToContents);
    }

    auto *procBox = new QWidget(view);
    auto *procLayout = new QVBoxLayout(procBox);
    procLayout->setContentsMargins(0, 0, 0, 0);
    procLayout->setSpacing(4);
    procLayout->addWidget(m_gpuProcessNote);
    procLayout->addWidget(m_gpuTable);

    layout->addWidget(makeBanner(QStringLiteral("PROCESSES"),
        ui_theme::accent(), view));
    layout->addWidget(
        makeCard(QStringLiteral("PROCESSES"), procBox, view), 2);

    auto *scroll = new QScrollArea(view);
    scroll->setObjectName(QStringLiteral("ddScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setWidget(content);
    content->setAttribute(Qt::WA_StyledBackground, true);
    auto *outer = new QVBoxLayout(view);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(scroll);
    return view;
}

QWidget *DashboardPanel::buildSensorsView() {
    auto *view = new QWidget(this);
    auto *content = new QWidget(view);
    content->setObjectName(QStringLiteral("ddScrollContent"));
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 12, 12, 8);
    layout->setSpacing(8);

    m_sensorTileHot = new QLabel(QStringLiteral("--"), view);
    m_sensorTileHot->setObjectName(QStringLiteral("ddSensorTileHot"));
    m_sensorTileFans = new QLabel(QStringLiteral("--"), view);
    m_sensorTileFans->setObjectName(QStringLiteral("ddSensorTileFans"));
    m_sensorTilePower = new QLabel(QStringLiteral("--"), view);
    m_sensorTilePower->setObjectName(QStringLiteral("ddSensorTilePower"));
    m_sensorTileBattery = new QLabel(QStringLiteral("--"), view);
    m_sensorTileBattery->setObjectName(QStringLiteral("ddSensorTileBattery"));

    auto *tiles = new QHBoxLayout();
    tiles->setSpacing(10);
    tiles->addWidget(makeTile(QStringLiteral("HOTTEST"), m_sensorTileHot,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("FANS"), m_sensorTileFans,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("POWER"), m_sensorTilePower,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("BATTERY"), m_sensorTileBattery,
                              nullptr, view), 1);
    layout->addLayout(tiles);

    m_sensorSummary = new QLabel(QStringLiteral("--"), view);
    m_sensorSummary->setObjectName(QStringLiteral("ddSensorSummary"));
    m_sensorSummary->setFont(monoFont(11));
    m_sensorSummary->setWordWrap(true);
    m_sensorSummary->setMinimumWidth(1);

    layout->addWidget(makeBanner(QStringLiteral("THERMAL & POWER"),
        ui_theme::accent(), view));
    layout->addWidget(
        makeCard(QStringLiteral("SENSORS"), m_sensorSummary, view), 1);

    m_sensorTree = new QTreeWidget(view);
    m_sensorTree->setObjectName(QStringLiteral("ddSensorTree"));
    m_sensorTree->setColumnCount(4);
    m_sensorTree->setHeaderLabels({QStringLiteral("CHIP"),
                                  QStringLiteral("SENSOR"),
                                  QStringLiteral("VALUE"),
                                  QStringLiteral("LIMIT")});
    m_sensorTree->setRootIsDecorated(false);
    m_sensorTree->setSelectionMode(QAbstractItemView::NoSelection);
    m_sensorTree->setFocusPolicy(Qt::NoFocus);
    m_sensorTree->header()->setSectionResizeMode(0,
                                                QHeaderView::ResizeToContents);
    m_sensorTree->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_sensorTree->header()->setSectionResizeMode(2,
                                                QHeaderView::ResizeToContents);
    m_sensorTree->header()->setSectionResizeMode(3,
                                                QHeaderView::ResizeToContents);
    m_sensorTree->setMinimumHeight(150);

    layout->addWidget(makeBanner(QStringLiteral("HWMON READINGS"),
        ui_theme::banner(), view));
    layout->addWidget(
        makeCard(QStringLiteral("READINGS"), m_sensorTree, view), 2);

    m_chartSensorTemp = new TimeseriesChart(view);
    m_chartSensorTemp->setUnit(QStringLiteral("Celsius"));
    m_chartSensorTemp->setSeriesName(QStringLiteral("crowsnest.sensor.temp"));
    m_chartSensorPower = new TimeseriesChart(view);
    m_chartSensorPower->setUnit(QStringLiteral("Watts"));
    m_chartSensorPower->setSeriesName(QStringLiteral("crowsnest.sensor.power"));

    auto *charts = new QHBoxLayout();
    charts->setSpacing(10);
    charts->addWidget(makeChartCard(QStringLiteral("hottest sensor"),
                                    m_chartSensorTemp, view), 1);
    charts->addWidget(makeChartCard(QStringLiteral("sensor power"),
                                    m_chartSensorPower, view), 1);
    layout->addLayout(charts, 1);

    m_batterySummary = new QLabel(QStringLiteral("--"), view);
    m_batterySummary->setObjectName(QStringLiteral("ddBatterySummary"));
    m_batterySummary->setFont(monoFont(11));
    m_batterySummary->setWordWrap(true);
    m_batterySummary->setMinimumWidth(1);
    m_batteryDetail = new QLabel(QStringLiteral("--"), view);
    m_batteryDetail->setObjectName(QStringLiteral("ddBatteryDetail"));
    m_batteryDetail->setFont(monoFont(10));
    m_batteryDetail->setWordWrap(false);
    m_batteryDetail->setMinimumWidth(1);
    m_adapters = new QLabel(QStringLiteral("--"), view);
    m_adapters->setObjectName(QStringLiteral("ddAdapters"));
    m_adapters->setFont(monoFont(10));
    m_adapters->setMinimumWidth(1);

    auto *battTop = new QWidget(view);
    auto *battTopLayout = new QVBoxLayout(battTop);
    battTopLayout->setContentsMargins(0, 0, 0, 0);
    battTopLayout->setSpacing(4);
    battTopLayout->addWidget(m_batterySummary);
    battTopLayout->addWidget(m_adapters);

    layout->addWidget(makeBanner(QStringLiteral("BATTERY"),
        ui_theme::warn(), view));
    auto *battRow = new QHBoxLayout();
    battRow->setSpacing(10);
    battRow->addWidget(
        makeCard(QStringLiteral("BATTERY"), battTop, view), 1);
    battRow->addWidget(
        makeCard(QStringLiteral("DETAIL"), m_batteryDetail, view), 1);
    layout->addLayout(battRow, 1);

    auto *scroll = new QScrollArea(view);
    scroll->setObjectName(QStringLiteral("ddScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setWidget(content);
    content->setAttribute(Qt::WA_StyledBackground, true);
    auto *outer = new QVBoxLayout(view);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(scroll);
    return view;
}

QWidget *DashboardPanel::buildHostView() {
    auto *view = new QWidget(this);
    auto *content = new QWidget(view);
    content->setObjectName(QStringLiteral("ddScrollContent"));
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 12, 12, 8);
    layout->setSpacing(8);

    // --- Live vitals tiles (the inventory cards stay below).
    m_hostTileCpu = new QLabel(QStringLiteral("--"), view);
    m_hostTileCpu->setObjectName(QStringLiteral("ddHostTileCpu"));
    m_hostTileLoad = new QLabel(QStringLiteral("--"), view);
    m_hostTileLoad->setObjectName(QStringLiteral("ddHostTileLoad"));
    m_hostTileAvail = new QLabel(QStringLiteral("--"), view);
    m_hostTileAvail->setObjectName(QStringLiteral("ddHostTileAvail"));
    m_hostTileDisk = new QLabel(QStringLiteral("--"), view);
    m_hostTileDisk->setObjectName(QStringLiteral("ddHostTileDisk"));

    auto *tiles = new QHBoxLayout();
    tiles->setSpacing(10);
    tiles->addWidget(makeTile(QStringLiteral("HOST CPU"), m_hostTileCpu,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("LOAD 1M"), m_hostTileLoad,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("MEM AVAIL"), m_hostTileAvail,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("DISK FREE"), m_hostTileDisk,
                              nullptr, view), 1);
    layout->addLayout(tiles);

    m_hostInfoSummary = new QLabel(QStringLiteral("--"), view);
    m_hostInfoSummary->setObjectName(QStringLiteral("ddHostInfoSummary"));
    m_hostInfoSummary->setFont(monoFont(13, true));

    layout->addWidget(makeBanner(QStringLiteral("HOST INVENTORY"),
        ui_theme::accent(), view));
    layout->addWidget(
        makeCard(QStringLiteral("HOST INVENTORY"), m_hostInfoSummary, view), 1);

    // --- Load history (Crowsnest-own counter; no honest hostLoad analogue
    // exists beyond it on Windows, which stays "--").
    m_chartHostPage = new TimeseriesChart(view);
    m_chartHostPage->setUnit(QStringLiteral("Load"));
    m_chartHostPage->setSeriesName(QStringLiteral("crowsnest.host.load1"));

    layout->addWidget(makeBanner(QStringLiteral("LOAD OVER TIME"),
        ui_theme::banner(), view));
    layout->addWidget(makeChartCard(QStringLiteral("load average (1m)"),
                                    m_chartHostPage, view));

    auto *row1 = new QHBoxLayout;
    row1->setSpacing(10);
    m_hostPlatform = new QLabel(QStringLiteral("--"), view);
    m_hostPlatform->setObjectName(QStringLiteral("ddHostPlatform"));
    m_hostPlatform->setFont(monoFont(10));
    m_hostPlatform->setWordWrap(false);
    row1->addWidget(makeCard(QStringLiteral("PLATFORM"), m_hostPlatform, view), 1);
    m_hostCpuInfo = new QLabel(QStringLiteral("--"), view);
    m_hostCpuInfo->setObjectName(QStringLiteral("ddHostCpuInfo"));
    m_hostCpuInfo->setFont(monoFont(10));
    m_hostCpuInfo->setWordWrap(false);
    row1->addWidget(makeCard(QStringLiteral("CPU"), m_hostCpuInfo, view), 1);
    layout->addLayout(row1, 1);

    auto *row2 = new QHBoxLayout;
    row2->setSpacing(10);
    m_hostFilesystems = new QLabel(QStringLiteral("--"), view);
    m_hostFilesystems->setObjectName(QStringLiteral("ddHostFilesystems"));
    m_hostFilesystems->setFont(monoFont(10));
    m_hostFilesystems->setWordWrap(false);
    row2->addWidget(
        makeCard(QStringLiteral("FILESYSTEMS"), m_hostFilesystems, view), 1);
    m_hostNetwork = new QLabel(QStringLiteral("--"), view);
    m_hostNetwork->setObjectName(QStringLiteral("ddHostNetInfo"));
    m_hostNetwork->setFont(monoFont(10));
    m_hostNetwork->setWordWrap(false);
    row2->addWidget(makeCard(QStringLiteral("NETWORK"), m_hostNetwork, view), 1);
    layout->addLayout(row2, 1);

    auto *row3 = new QHBoxLayout;
    row3->setSpacing(10);
    m_kernel = new QLabel(QStringLiteral("--"), view);
    m_kernel->setObjectName(QStringLiteral("ddKernel"));
    m_kernel->setFont(monoFont(10));
    m_kernel->setWordWrap(false);
    layout->addWidget(makeBanner(QStringLiteral("KERNEL & LIMITS"),
        ui_theme::warn(), view));
    row3->addWidget(
        makeCard(QStringLiteral("KERNEL & LIMITS"), m_kernel, view), 1);
    layout->addLayout(row3, 1);

    for (QLabel *label : {m_hostPlatform, m_hostCpuInfo, m_hostFilesystems,
                          m_hostNetwork, m_kernel}) {
        label->setMinimumWidth(1);
    }

    auto *scroll = new QScrollArea(view);
    scroll->setObjectName(QStringLiteral("ddScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setWidget(content);
    content->setAttribute(Qt::WA_StyledBackground, true);
    auto *outer = new QVBoxLayout(view);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(scroll);
    return view;
}

QWidget *DashboardPanel::buildSecurityView() {
    auto *view = new QWidget(this);
    auto *content = new QWidget(view);
    content->setObjectName(QStringLiteral("ddScrollContent"));
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 12, 12, 8);
    layout->setSpacing(8);

    // --- Posture + threat tiles; setters feed their own tile below.
    m_secTileExposure = new QLabel(QStringLiteral("--"), view);
    m_secTileExposure->setObjectName(QStringLiteral("ddSecTileExposure"));
    m_secTileFindings = new QLabel(QStringLiteral("--"), view);
    m_secTileFindings->setObjectName(QStringLiteral("ddSecTileFindings"));
    m_secTileThreats = new QLabel(QStringLiteral("--"), view);
    m_secTileThreats->setObjectName(QStringLiteral("ddSecTileThreats"));
    m_secTileFim = new QLabel(QStringLiteral("--"), view);
    m_secTileFim->setObjectName(QStringLiteral("ddSecTileFim"));

    auto *tiles = new QHBoxLayout();
    tiles->setSpacing(10);
    tiles->addWidget(makeTile(QStringLiteral("EXPOSURE"), m_secTileExposure,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("FINDINGS"), m_secTileFindings,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("THREATS"), m_secTileThreats,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("FILE CHANGES"), m_secTileFim,
                              nullptr, view), 1);
    layout->addLayout(tiles);

    m_securitySummary = new QLabel(QStringLiteral("--"), view);
    m_securitySummary->setObjectName(QStringLiteral("ddSecuritySummary"));
    m_securitySummary->setFont(monoFont(14, true));

    m_security = new QLabel(QStringLiteral("--"), view);
    m_security->setObjectName(QStringLiteral("ddSecurity"));
    m_security->setFont(monoFont(10));
    m_security->setWordWrap(false);

    m_threats = new QLabel(QStringLiteral("--"), view);
    m_threats->setObjectName(QStringLiteral("ddThreats"));
    m_threats->setFont(monoFont(10));
    m_threats->setWordWrap(false);

    m_fimSummary = new QLabel(QStringLiteral("--"), view);
    m_fimSummary->setObjectName(QStringLiteral("ddFimSummary"));
    m_fimSummary->setFont(monoFont(13, true));

    m_fim = new QLabel(QStringLiteral("--"), view);
    m_fim->setObjectName(QStringLiteral("ddFim"));
    m_fim->setFont(monoFont(10));
    m_fim->setWordWrap(false);

    layout->addWidget(makeBanner(QStringLiteral("SANDBOX EXPOSURE"),
        ui_theme::accent(), view));
    layout->addWidget(
        makeCard(QStringLiteral("SANDBOX EXPOSURE"), m_securitySummary, view));
    layout->addWidget(
        makeCard(QStringLiteral("HARDENING FINDINGS"), m_security, view), 1);

    layout->addWidget(makeBanner(QStringLiteral("THREATS"),
        ui_theme::warn(), view));
    layout->addWidget(
        makeCard(QStringLiteral("THREATS (log-based SIEM)"), m_threats, view), 1);

    layout->addWidget(makeBanner(QStringLiteral("FILE INTEGRITY"),
        ui_theme::warn(), view));
    layout->addWidget(
        makeCard(QStringLiteral("FILE INTEGRITY (FIM)"), m_fimSummary, view));
    layout->addWidget(makeCard(QStringLiteral("FILE CHANGES"), m_fim, view), 1);

    m_security->setMinimumWidth(1);
    m_threats->setMinimumWidth(1);
    m_fim->setMinimumWidth(1);

    auto *scroll = new QScrollArea(view);
    scroll->setObjectName(QStringLiteral("ddScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setWidget(content);
    content->setAttribute(Qt::WA_StyledBackground, true);
    auto *outer = new QVBoxLayout(view);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(scroll);
    return view;
}


QWidget *DashboardPanel::buildIntegrationsView() {
    auto *view = new QWidget(this);
    auto *scroll = new QScrollArea(view);
    scroll->setObjectName(QStringLiteral("ddScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *content = new QWidget;
    content->setObjectName(QStringLiteral("ddScrollContent"));
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 12, 12, 8);
    layout->setSpacing(10);

    // First run sits on top of the board: the same facts, ordered as the
    // steps somebody actually takes on a new machine.
    auto *setup = new QFrame(content);
    setup->setObjectName(QStringLiteral("ddCard"));
    m_onboardingCard = setup;
    auto *setupLayout = new QVBoxLayout(setup);
    setupLayout->setContentsMargins(14, 12, 14, 12);
    setupLayout->setSpacing(6);
    auto *setupHead = new QHBoxLayout;
    setupHead->setSpacing(8);
    setupHead->addWidget(makeTitle(QStringLiteral("FIRST RUN"), setup), 1);
    auto *dismiss = new QPushButton(QStringLiteral("DISMISS"), setup);
    dismiss->setObjectName(QStringLiteral("ddOnboardingDismiss"));
    dismiss->setCursor(Qt::PointingHandCursor);
    dismiss->setFocusPolicy(Qt::NoFocus);
    connect(dismiss, &QPushButton::clicked, this, [this]() {
        setOnboardingHidden(true);
        emit onboardingDismissed();
    });
    setupHead->addWidget(dismiss);
    setupLayout->addLayout(setupHead);
    m_integrationChecklist = new QLabel(setup);
    m_integrationChecklist->setObjectName(QStringLiteral("ddIntegrationChecklist"));
    m_integrationChecklist->setFont(monoFont(9));
    m_integrationChecklist->setWordWrap(true);
    m_integrationChecklist->setMinimumWidth(1);
    setupLayout->addWidget(m_integrationChecklist);
    layout->addWidget(setup);

    auto *summaryCard = new QFrame(content);
    summaryCard->setObjectName(QStringLiteral("ddCard"));
    auto *summaryLayout = new QVBoxLayout(summaryCard);
    summaryLayout->setContentsMargins(14, 10, 14, 10);
    summaryLayout->setSpacing(4);
    m_integrationSummary = new QLabel(summaryCard);
    m_integrationSummary->setObjectName(QStringLiteral("ddIntegrationSummary"));
    m_integrationSummary->setFont(monoFont(10));
    m_integrationSummary->setWordWrap(true);
    m_integrationSummary->setMinimumWidth(1);
    summaryLayout->addWidget(m_integrationSummary);
    auto *legend = new QLabel(
        QStringLiteral("LIVE = data arrived · READY = enabled, nothing yet · "
                       "OFF = switch off · MISSING = not on this machine · "
                       "GATED = this OS has no such surface"),
        summaryCard);
    legend->setObjectName(QStringLiteral("ddIntegrationLegend"));
    legend->setFont(monoFont(8));
    legend->setWordWrap(true);
    legend->setMinimumWidth(1);
    summaryLayout->addWidget(legend);
    layout->addWidget(summaryCard);

    const QList<IntegrationTile> tiles =
        buildIntegrationTiles(IntegrationInputs{});
    QString currentGroup;
    QVBoxLayout *groupLayout = nullptr;
    auto *groupCard = static_cast<QFrame *>(nullptr);
    for (const IntegrationTile &t : tiles) {
        if (t.group != currentGroup) {
            currentGroup = t.group;
            layout->addWidget(makeBanner(currentGroup, ui_theme::accent(), view));
            groupCard = new QFrame(content);
            groupCard->setObjectName(QStringLiteral("ddCard"));
            groupLayout = new QVBoxLayout(groupCard);
            groupLayout->setContentsMargins(0, 0, 0, 0);
            groupLayout->setSpacing(0);
            layout->addWidget(groupCard);
        }
        if (groupLayout == nullptr) {
            continue;
        }
        auto *row = new QFrame(groupCard);
        row->setObjectName(QStringLiteral("ddIntegrationRow"));
        auto *rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(14, 8, 14, 8);
        rowLayout->setSpacing(10);
        auto *text = new QVBoxLayout;
        text->setSpacing(2);
        auto *name = new QLabel(t.name, row);
        name->setObjectName(QStringLiteral("ddIntegrationName"));
        name->setFont(monoFont(9, true));
        auto *evidence = new QLabel(row);
        evidence->setObjectName(QStringLiteral("ddIntegrationEvidence"));
        evidence->setFont(monoFont(9));
        evidence->setMinimumWidth(1);
        text->addWidget(name);
        text->addWidget(evidence);
        rowLayout->addLayout(text, 1);
        auto *state = new QLabel(row);
        state->setObjectName(QStringLiteral("ddIntegrationState"));
        state->setFont(monoFont(9, true));
        state->setFixedWidth(58);
        state->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        rowLayout->addWidget(state);
        if (!t.page.isEmpty()) {
            auto *open = new QPushButton(QStringLiteral("OPEN"), row);
            open->setObjectName(QStringLiteral("ddIntegrationOpen"));
            open->setCursor(Qt::PointingHandCursor);
            open->setFocusPolicy(Qt::NoFocus);
            const QString page = t.page;
            connect(open, &QPushButton::clicked, this, [this, page]() {
                if (m_rail == nullptr) {
                    return;
                }
                for (int i = 0; i < m_rail->count(); ++i) {
                    if (m_rail->item(i)->text() == page) {
                        m_rail->setCurrentRow(i);
                        return;
                    }
                }
            });
            rowLayout->addWidget(open);
        } else {
            rowLayout->addSpacing(46);
        }
        m_integrationState.insert(t.name, state);
        m_integrationEvidence.insert(t.name, evidence);
        groupLayout->addWidget(row);
        auto *rule = new QFrame(groupCard);
        rule->setObjectName(QStringLiteral("ddIntegrationRule"));
        rule->setFixedHeight(1);
        rule->setStyleSheet(
            QStringLiteral("background-color: %1;").arg(ui_theme::border()));
        groupLayout->addWidget(rule);
    }

    layout->addStretch(1);
    scroll->setWidget(content);
    auto *outer = new QVBoxLayout(view);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addWidget(scroll);
    updateIntegrations();
    return view;
}

void DashboardPanel::updateIntegrations() {
    if (m_integrationSummary == nullptr) {
        return;
    }
    const QList<IntegrationTile> tiles =
        buildIntegrationTiles(m_integrationInputs);
    for (const IntegrationTile &t : tiles) {
        auto *state = m_integrationState.value(t.name);
        if (state != nullptr) {
            state->setText(t.state);
            const QString colour =
                t.state == QStringLiteral("LIVE") ? ui_theme::ok()
                : t.state == QStringLiteral("READY") ? ui_theme::accent()
                                                     : ui_theme::muted();
            state->setStyleSheet(QStringLiteral("color: %1;").arg(colour));
        }
        auto *evidence = m_integrationEvidence.value(t.name);
        if (evidence != nullptr) {
            evidence->setText(t.evidence);
        }
    }
    m_integrationSummary->setText(integrationSummaryText(tiles));

    const bool anyTelemetry = m_integrationInputs.traces
        || m_integrationInputs.statsd || m_integrationInputs.checks > 0
        || m_integrationInputs.tlsTargets > 0;
    const struct { const char *label; bool done; } steps[] = {
        {"host data", m_integrationInputs.host},
        {"focus provider", m_integrationInputs.focus},
        {"machine labels", m_integrationInputs.labels > 0},
        {"a telemetry source", anyTelemetry},
        {"relay linked", m_integrationInputs.relay},
        {"history ring", m_integrationInputs.history},
    };
    int done = 0;
    QStringList rows;
    for (const auto &step : steps) {
        if (step.done) {
            ++done;
        }
        rows << QStringLiteral("%1 %2")
                    .arg(step.done ? QStringLiteral("✓")
                                   : QStringLiteral("·"))
                    .arg(QString::fromLatin1(step.label));
    }
    m_integrationChecklist->setText(
        QStringLiteral("%1/6  %2%3")
            .arg(done)
            .arg(rows.join(QStringLiteral("   ")))
            .arg(done == 6 ? QStringLiteral("   - setup complete") : QString()));
}

QWidget *DashboardPanel::buildTracesView() {
    auto *view = new QWidget(this);
    auto *content = new QWidget(view);
    content->setObjectName(QStringLiteral("ddScrollContent"));
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 12, 12, 8);
    layout->setSpacing(8);

    // --- Span-flow tiles.
    m_traceTileTraces = new QLabel(QStringLiteral("--"), view);
    m_traceTileTraces->setObjectName(QStringLiteral("ddTraceTileTraces"));
    m_traceTileSpans = new QLabel(QStringLiteral("--"), view);
    m_traceTileSpans->setObjectName(QStringLiteral("ddTraceTileSpans"));
    m_traceTileErrors = new QLabel(QStringLiteral("--"), view);
    m_traceTileErrors->setObjectName(QStringLiteral("ddTraceTileErrors"));
    m_traceTileServices = new QLabel(QStringLiteral("--"), view);
    m_traceTileServices->setObjectName(QStringLiteral("ddTraceTileServices"));

    auto *tiles = new QHBoxLayout();
    tiles->setSpacing(10);
    tiles->addWidget(makeTile(QStringLiteral("TRACES"), m_traceTileTraces,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("SPANS"), m_traceTileSpans,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("ERRORS"), m_traceTileErrors,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("SERVICES"),
                              m_traceTileServices, nullptr, view), 1);
    layout->addLayout(tiles);

    m_traceSummary = new QLabel(QStringLiteral("--"), view);
    m_traceSummary->setObjectName(QStringLiteral("ddTraceSummary"));
    m_traceSummary->setFont(monoFont(13, true));

    m_traceMap = new QLabel(QStringLiteral("--"), view);
    m_traceMap->setObjectName(QStringLiteral("ddTraceMap"));
    m_traceMap->setFont(monoFont(10));
    m_traceMap->setWordWrap(false);

    m_traceServices = new QLabel(QStringLiteral("--"), view);
    m_traceServices->setObjectName(QStringLiteral("ddTraceServices"));
    m_traceServices->setFont(monoFont(10));
    m_traceServices->setWordWrap(false);

    m_traceRecent = new QLabel(QStringLiteral("--"), view);
    m_traceRecent->setObjectName(QStringLiteral("ddTraceRecent"));
    m_traceRecent->setFont(monoFont(10));
    m_traceRecent->setWordWrap(false);

    layout->addWidget(makeBanner(QStringLiteral("APM / TRACES"),
        ui_theme::accent(), view));
    layout->addWidget(
        makeCard(QStringLiteral("APM (OTLP :4318)"), m_traceSummary, view));

    // --- Latency history (mean service latency per sample; spans are
    // forwarded host-side - per-app latency is not an agent metric).
    m_chartTrace = new TimeseriesChart(view);
    m_chartTrace->setUnit(QStringLiteral("Milliseconds"));
    m_chartTrace->setSeriesName(QStringLiteral("crowsnest.trace.latency"));

    layout->addWidget(makeBanner(QStringLiteral("LATENCY"),
        ui_theme::banner(), view));
    layout->addWidget(makeChartCard(QStringLiteral("mean service latency"),
                                    m_chartTrace, view));

    layout->addWidget(makeBanner(QStringLiteral("SERVICES"),
        ui_theme::warn(), view));
    auto *row = new QHBoxLayout;
    row->setSpacing(10);
    row->addWidget(makeCard(QStringLiteral("SERVICE MAP"), m_traceMap, view), 1);
    row->addWidget(
        makeCard(QStringLiteral("SERVICE LATENCY"), m_traceServices, view), 1);
    layout->addLayout(row, 1);
    layout->addWidget(
        makeCard(QStringLiteral("RECENT TRACES"), m_traceRecent, view), 1);

    m_traceMap->setMinimumWidth(1);
    m_traceServices->setMinimumWidth(1);
    m_traceRecent->setMinimumWidth(1);

    auto *scroll = new QScrollArea(view);
    scroll->setObjectName(QStringLiteral("ddScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setWidget(content);
    content->setAttribute(Qt::WA_StyledBackground, true);
    auto *outer = new QVBoxLayout(view);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(scroll);
    return view;
}

QWidget *DashboardPanel::buildSoftwareView() {
    auto *view = new QWidget(this);
    auto *content = new QWidget(view);
    content->setObjectName(QStringLiteral("ddScrollContent"));
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 12, 12, 8);
    layout->setSpacing(8);

    // --- SBOM tiles (M23 model: entries resolve focused-app files).
    m_sweTilePkgs = new QLabel(QStringLiteral("--"), view);
    m_sweTilePkgs->setObjectName(QStringLiteral("ddSweTilePkgs"));
    m_sweTileLibs = new QLabel(QStringLiteral("--"), view);
    m_sweTileLibs->setObjectName(QStringLiteral("ddSweTileLibs"));
    m_sweTileResolved = new QLabel(QStringLiteral("--"), view);
    m_sweTileResolved->setObjectName(QStringLiteral("ddSweTileResolved"));
    m_sweTileFams = new QLabel(QStringLiteral("--"), view);
    m_sweTileFams->setObjectName(QStringLiteral("ddSweTileFams"));

    auto *tiles = new QHBoxLayout();
    tiles->setSpacing(10);
    tiles->addWidget(makeTile(QStringLiteral("PACKAGES"), m_sweTilePkgs,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("LIBRARIES"), m_sweTileLibs,
                              nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("RESOLVED"),
                              m_sweTileResolved, nullptr, view), 1);
    tiles->addWidget(makeTile(QStringLiteral("PURL FAMILIES"),
                              m_sweTileFams, nullptr, view), 1);
    layout->addLayout(tiles);

    m_softwareSummary = new QLabel(QStringLiteral("--"), view);
    m_softwareSummary->setObjectName(QStringLiteral("ddSoftwareSummary"));
    m_softwareSummary->setFont(monoFont(13, true));

    m_software = new QLabel(QStringLiteral("--"), view);
    m_software->setObjectName(QStringLiteral("ddSoftware"));
    m_software->setFont(monoFont(10));
    m_software->setWordWrap(false);

    layout->addWidget(makeBanner(QStringLiteral("SBOM / SOFTWARE"),
        ui_theme::accent(), view));
    layout->addWidget(
        makeCard(QStringLiteral("SBOM (focused app)"), m_softwareSummary, view));
    layout->addWidget(
        makeCard(QStringLiteral("PACKAGES"), m_software, view), 1);

    m_software->setMinimumWidth(1);

    auto *scroll = new QScrollArea(view);
    scroll->setObjectName(QStringLiteral("ddScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setWidget(content);
    content->setAttribute(Qt::WA_StyledBackground, true);
    auto *outer = new QVBoxLayout(view);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(scroll);
    return view;
}

void DashboardPanel::setSnapshot(const DisplaySnapshot &snapshot) {
    m_boardInputs.appCpuValid = snapshot.cpuValid;
    m_boardInputs.appCpuPercent = snapshot.cpuPercent;
    m_boardInputs.appRssKb = snapshot.rssKb;
    m_boardInputs.appNetRxPerSec = snapshot.focusNetRxPerSec;
    m_boardInputs.appNetTxPerSec = snapshot.focusNetTxPerSec;
    m_boardInputs.hostAvailable = snapshot.hostAvailable;
    m_boardInputs.hostCpuPercent = snapshot.hostCpuPercent;
    m_boardInputs.hostMemAvailableKb = snapshot.hostMemAvailableKb;
    m_boardInputs.hostLoad1 = snapshot.hostLoad1;
    m_boardInputs.netRxPerSec = snapshot.hostNetRxPerSec;
    m_boardInputs.netTxPerSec = snapshot.hostNetTxPerSec;
    m_boardInputs.diskAvailable = snapshot.disksAvailable;
    m_boardInputs.diskUtilPercent = 0.0;
    for (const DiskRow &row : snapshot.disks) {
        m_boardInputs.diskUtilPercent =
            qMax(m_boardInputs.diskUtilPercent, row.utilPercent);
    }
    m_boardInputs.tcpAvailable = snapshot.tcpHealthAvailable;
    m_boardInputs.tcpRetransPercent = snapshot.tcpHealth.retransPercent;
    m_boardInputs.containersRunning = m_boardDockerRunning;
    m_boardInputs.kubePods = m_boardKubePods;
    m_boardInputs.processes = snapshot.hostProcessCount;
    m_boardInputs.cloudMonthlyUsd = snapshot.cloud.projectedMonthlyUsd;
    updateBoardValues();
    m_integrationInputs.host = snapshot.hostAvailable;
    m_integrationInputs.focus = snapshot.focusAvailable;
    m_integrationInputs.focusProvider = snapshot.focusProvider;
    m_integrationInputs.sensors = snapshot.sensors.available;
    m_integrationInputs.sensorChips = snapshot.sensors.chips.size();
    m_integrationInputs.gpu = snapshot.gpu.ok && !snapshot.gpu.devices.isEmpty();
    m_integrationInputs.gpuDevices = snapshot.gpu.devices.size();
    m_integrationInputs.cloud = snapshot.cloud.available;
    m_integrationInputs.cloudProvider = cloudProviderName(snapshot.cloud.identity.provider);
    updateIntegrations();
    // M84: the console reports its own footprint. This is a two-line string
    // rebuild on a label that is usually hidden, so it costs nothing next to
    // the process tree above.
    m_liveSelf = snapshot.self;
    m_liveTick = snapshot.tick;
    if (m_settingsGeneral != nullptr) {
        applySettingsInfo();
    }
    m_appValue->setText(snapshot.appName);
    m_pidValue->setText(QStringLiteral("pid %1").arg(snapshot.pid));
    m_cpuValue->setText(snapshot.cpu);
    m_memValue->setText(snapshot.memory);
    m_procCount->setText(QString::number(snapshot.processes.size()));

    // Processes-page fleet totals (M62): sum the per-row resource axes
    // and keep a CPU-vs-load history for the page chart.
    qint64 procsThreads = 0;
    qint64 procsFds = 0;
    double procsCpu = 0.0;
    for (const ProcessRow &row : snapshot.processes) {
        procsThreads += row.threads;
        if (row.fds >= 0) {
            procsFds += row.fds;
        }
        procsCpu += qMax(0.0, row.cpuPercent);
    }
    m_procTileProcs->setText(QString::number(snapshot.processes.size()));
    m_procTileThreads->setText(QString::number(procsThreads));
    m_procTileFds->setText(QString::number(procsFds));
    m_procTileLoad->setText(QString::number(snapshot.hostLoad1, 'f', 2));
    if (!snapshot.processes.isEmpty() && m_chartProcTotals != nullptr) {
        m_chartProcTotals->push(qBound<double>(0.0, procsCpu, 100000.0));
        m_chartProcTotals->pushB(qMax(0.0, snapshot.hostLoad1));
    }

    if (m_procNetNote != nullptr) {
        if (!m_osProcessNet) {
            m_procNetNote->setText(
                unsupportedOsText(QStringLiteral("processNet")));
        } else if (snapshot.processNetWarming) {
            m_procNetNote->setText(
                QStringLiteral("net / ports: warming up (tcp only)"));
        } else {
            m_procNetNote->setText(
                QStringLiteral("%1 (tcp only)")
                    .arg(processNetSummaryText(snapshot.processNetTracked,
                                               snapshot.processNetUnattributed)));
        }
    }

    if (m_procDiskNote != nullptr) {
        if (!m_osProcessDisk) {
            m_procDiskNote->setText(
                unsupportedOsText(QStringLiteral("processDisk")));
        } else if (snapshot.processes.isEmpty()) {
            m_procDiskNote->setText(
                QStringLiteral("disk: no focused process group"));
        } else {
            bool warming = false;
            for (const ProcessRow &row : snapshot.processes) {
                if (row.diskReadPerSec < 0.0 && row.diskWritePerSec < 0.0) {
                    warming = true;
                } else {
                    warming = false;
                    break;
                }
            }
            m_procDiskNote->setText(
                warming ? QStringLiteral("disk: warming up (block i/o)")
                        : QStringLiteral(
                              "disk: block i/o per process "
                              "(physical bytes; iotop semantics)"));
        }
    }
    if (m_diskTopNote != nullptr && m_diskTop != nullptr) {
        if (!m_osProcessDiskScan) {
            m_diskTopNote->setText(
                unsupportedOsText(QStringLiteral("diskTop")));
            m_diskTop->setText(QStringLiteral("--"));
        } else {
            m_diskTopNote->setText(processDiskSummaryText(
                snapshot.processDiskTracked, snapshot.processDiskUnreadable,
                snapshot.processDiskReadPerSec, snapshot.processDiskWritePerSec));
            m_diskTop->setText(processDiskConsumerText(snapshot.processDiskTop));
        }
    }

    if (m_gpuSummary != nullptr) {
        const GpuReading &gpu = snapshot.gpu;
        m_gpuTable->clear();
        if (!m_osGpu) {
            m_gpuSummary->setText(
                unsupportedOsText(QStringLiteral("gpu")));
            m_gpuTileUtil->setText(QStringLiteral("--"));
            m_gpuTileMem->setText(QStringLiteral("--"));
            m_gpuTileTemp->setText(QStringLiteral("--"));
            m_gpuTileProcs->setText(QStringLiteral("--"));
            m_gpuDevices->setText(QStringLiteral("--"));
            m_gpuProcessNote->setText(
                unsupportedOsText(QStringLiteral("gpuProcess")));
        } else if (!gpu.ok) {
            m_gpuSummary->setText(
                gpuSummaryText(gpu, false, false, 0));
            m_gpuTileUtil->setText(QStringLiteral("--"));
            m_gpuTileMem->setText(QStringLiteral("--"));
            m_gpuTileTemp->setText(QStringLiteral("--"));
            m_gpuTileProcs->setText(QStringLiteral("--"));
            m_gpuDevices->setText(QStringLiteral("--"));
            m_gpuProcessNote->setText(QStringLiteral("--"));
        } else {
            double bestUtil = -1.0;
            quint64 memUsed = 0;
            quint64 memTotal = 0;
            double bestTemp = -1.0;
            for (const GpuDevice &device : gpu.devices) {
                bestUtil = qMax(bestUtil, device.utilPercent);
                bestTemp = qMax(bestTemp, device.tempC);
                if (device.memUsed > memUsed || memUsed == 0) {
                    memUsed = device.memUsed;
                }
                if (device.memTotal > memTotal) {
                    memTotal = device.memTotal;
                }
            }
            m_gpuSummary->setText(
                gpuSummaryText(gpu, snapshot.gpuWarming,
                               snapshot.gpuClientsAvailable,
                               gpu.processes.size()));
            m_gpuTileUtil->setText(
                bestUtil < 0.0
                    ? QStringLiteral("--")
                    : QStringLiteral("%1%").arg(bestUtil, 0, 'f', 1));
            m_gpuTileMem->setText(
                memTotal > 0
                    ? QStringLiteral("%1 / %2")
                          .arg(formatGpuBytes(memUsed),
                               formatGpuBytes(memTotal))
                    : formatGpuBytes(memUsed));
            m_gpuTileTemp->setText(
                bestTemp < 0.0
                    ? QStringLiteral("--")
                    : QStringLiteral("%1 C").arg(bestTemp, 0, 'f', 0));
            m_gpuTileProcs->setText(
                QString::number(gpu.processes.size()));
            m_gpuDevices->setText(gpuDeviceText(gpu));
            if (!m_osGpuProcess) {
                m_gpuProcessNote->setText(
                    QStringLiteral("per-process gpu: %1 reports device "
                                   "usage only").arg(m_osName));
            } else if (m_osGpuClients) {
                m_gpuProcessNote->setText(
                    snapshot.gpuWarming
                        ? QStringLiteral("gpu clients: warming up "
                                         "(engine deltas)")
                        : QStringLiteral("gpu clients: per-process engine "
                                         "time from /proc/<pid>/fdinfo"));
            } else {
                m_gpuProcessNote->setText(
                    QStringLiteral("gpu processes: per-process engine time "
                                   "from the system gpu counters"));
            }
            for (const GpuProcess &process : gpu.processes) {
                auto *item = new QTreeWidgetItem();
                item->setText(0, process.name);
                item->setText(1, QString::number(process.pid));
                item->setText(2, process.busyPercent < 0.0
                                      ? QStringLiteral("warming")
                                      : QStringLiteral("%1")
                                            .arg(process.busyPercent, 0, 'f', 1));
                item->setText(3, formatGpuBytes(process.memBytes));
                item->setText(4, process.engines);
                item->setTextAlignment(2, Qt::AlignRight | Qt::AlignVCenter);
                item->setTextAlignment(3, Qt::AlignRight | Qt::AlignVCenter);
                if (process.busyPercent >= 80.0) {
                    item->setForeground(0, QColor(QStringLiteral("#d1685f")));
                } else if (process.busyPercent >= 40.0) {
                    item->setForeground(0, QColor(QStringLiteral("#d8b25f")));
                }
                m_gpuTable->addTopLevelItem(item);
            }
            if (m_chartGpu != nullptr && bestUtil >= 0.0) {
                m_chartGpu->push(bestUtil);
            }
        }
    }

    if (m_sensorSummary != nullptr) {
        updateSensorsPanel(snapshot);
    }

    if (m_cloudTileProvider != nullptr) {
        updateCloudPanel(snapshot);
    }

    m_statusValue->setText(snapshot.status);
    if (m_statusBig != nullptr) {
        m_statusBig->setText(snapshot.status);
        m_statusBig->setStyleSheet(
            QStringLiteral("color:%1;").arg(statusColor(snapshot.status)));
    }
    m_statusValue->setStyleSheet(
        QStringLiteral("color:%1; background-color:#23262b; padding:3px 10px;"
                       " border-radius:3px;")
            .arg(statusColor(snapshot.status)));

    if (snapshot.cpuValid) {
        m_cpuStore.push(snapshot.cpuPercent);
        if (m_cpuSpark != nullptr) {
            m_cpuSpark->setValues(m_cpuStore.values());
        }
    }
    if (snapshot.rssKb > 0) {
        m_memStore.push(static_cast<double>(snapshot.rssKb));
        if (m_memSpark != nullptr) {
            m_memSpark->setValues(m_memStore.values());
        }
    }

    // Datadog-console chart feeds: one ring per metric; the widgets
    // gate paused pushes themselves. Cadence EWMA drives the time chip
    // and the delta labels.
    const qint64 tickMs = QDateTime::currentMSecsSinceEpoch();
    if (m_lastTickMs > 0) {
        const double gap = static_cast<double>(tickMs - m_lastTickMs);
        if (gap > 10.0 && gap < 60000.0) {
            m_cadenceMs = (m_cadenceMs <= 0.0)
                ? gap
                : (1.0 - 0.15) * m_cadenceMs + 0.15 * gap;
        }
    }
    m_lastTickMs = tickMs;

    m_procStore.push(static_cast<double>(snapshot.processes.size()));
    if (m_chartProc != nullptr) {
        m_chartProc->push(static_cast<double>(snapshot.processes.size()));
    }
    if (snapshot.cpuValid && m_chartCpu != nullptr) {
        m_chartCpu->push(snapshot.cpuPercent);
    }
    if (snapshot.rssKb > 0 && m_chartMem != nullptr) {
        m_chartMem->push(snapshot.rssKb / 1024.0);
    }
    if (snapshot.disksAvailable) {
        double readKb = 0.0;
        double writeKb = 0.0;
        double utilMax = 0.0;
        for (const DiskRow &disk : snapshot.disks) {
            readKb += disk.readKbPerSec;
            writeKb += disk.writeKbPerSec;
            utilMax = std::max(utilMax, disk.utilPercent);
        }
        m_diskReadStore.push(readKb);
        m_diskWriteStore.push(writeKb);
        m_diskUtilStore.push(utilMax);
        if (m_chartDisk != nullptr) {
            m_chartDisk->push(readKb);
            m_chartDisk->pushB(writeKb);
        }
        if (m_chartDiskUtil != nullptr) {
            m_chartDiskUtil->push(utilMax);
        }
        // Disks-page tiles + charts (M61j).
        m_diskTileRead->setText(QString::number(readKb, 'f', 1));
        m_diskTileWrite->setText(QString::number(writeKb, 'f', 1));
        m_diskTileUtil->setText(
            QStringLiteral("%1%").arg(utilMax, 0, 'f', 1));
        if (m_chartIoRw != nullptr) {
            m_chartIoRw->push(readKb);
            m_chartIoRw->pushB(writeKb);
        }
        if (m_chartIoUtil != nullptr) {
            m_chartIoUtil->push(utilMax);
        }
    } else {
        m_diskTileRead->setText(QStringLiteral("--"));
        m_diskTileWrite->setText(QStringLiteral("--"));
        m_diskTileUtil->setText(QStringLiteral("--"));
    }
    if (snapshot.ioPressureAvailable) {
        m_diskTilePsi->setText(
            QStringLiteral("%1%").arg(snapshot.ioPressure.someAvg10, 0, 'f', 1));
    } else {
        m_diskTilePsi->setText(m_osPsi ? QStringLiteral("--")
                                       : QStringLiteral("n/a"));
    }
    if (snapshot.hostAvailable && !snapshot.hostWarming
            && m_chartHostCpu != nullptr) {
        m_chartHostCpu->push(snapshot.hostCpuPercent);
    }
    if (snapshot.hostAvailable && m_chartHostMem != nullptr) {
        m_hostMemStore.push(
            static_cast<double>(snapshot.hostMemAvailableKb) / (1024.0 * 1024.0));
        m_chartHostMem->push(
            static_cast<double>(snapshot.hostMemAvailableKb) / (1024.0 * 1024.0));
    }
    // Host-page tiles + load history (M61k).
    if (snapshot.hostAvailable) {
        m_hostTileCpu->setText(
            QStringLiteral("%1%").arg(snapshot.hostCpuPercent, 0, 'f', 1));
        m_hostTileLoad->setText(QString::number(snapshot.hostLoad1, 'f', 2));
        m_hostTileAvail->setText(
            formatMemoryKb(snapshot.hostMemAvailableKb));
        const double diskTotal =
            static_cast<double>(snapshot.hostDiskTotalBytes);
        m_hostTileDisk->setText(
            diskTotal > 0.0
                ? QStringLiteral("%1%").arg(
                    100.0 * static_cast<double>(snapshot.hostDiskFreeBytes)
                    / diskTotal, 0, 'f', 0)
                : QStringLiteral("--"));
        if (m_chartHostPage != nullptr) {
            m_chartHostPage->push(snapshot.hostLoad1);
        }
    }
    if (snapshot.hostAvailable && m_chartLoad != nullptr) {
        m_loadStore.push(snapshot.hostLoad1);
        m_chartLoad->push(snapshot.hostLoad1);
        m_netRxStore.push(snapshot.hostNetRxPerSec / 1024.0);
        m_netTxStore.push(snapshot.hostNetTxPerSec / 1024.0);
        m_chartNet->push(snapshot.hostNetRxPerSec / 1024.0);
        m_chartNet->pushB(snapshot.hostNetTxPerSec / 1024.0);
    }
    // Network-page tiles + throughput history (M61l).
    int netEstablished = 0;
    for (const ConnectionRow &conn : snapshot.connections) {
        if (conn.state.contains(QLatin1String("ESTABLISHED"))) {
            ++netEstablished;
        }
    }
    m_netTileConns->setText(QString::number(snapshot.connections.size()));
    m_netTileEstab->setText(QString::number(netEstablished));
    if (snapshot.tcpHealthAvailable) {
        m_netTileRetrans->setText(
            QStringLiteral("%1%").arg(snapshot.tcpHealth.retransPercent,
                                      0, 'f', 2));
        m_netTileRetrans->setStyleSheet(
            QStringLiteral("color: %1;").arg(
                snapshot.tcpHealth.retransPercent >= 1.0
                    ? ui_theme::crit()
                    : (snapshot.tcpHealth.retransPercent >= 0.5
                        ? ui_theme::warn()
                        : ui_theme::text())));
    } else {
        m_netTileRetrans->setText(m_osTcpCounters ? QStringLiteral("--")
                                                  : QStringLiteral("n/a"));
    }
    if (snapshot.hostAvailable) {
        m_netTileTx->setText(
            QStringLiteral("%1").arg(snapshot.hostNetTxPerSec / 1024.0, 0, 'f', 1));
        if (m_chartNetPage != nullptr) {
            m_chartNetPage->push(snapshot.hostNetRxPerSec / 1024.0);
            m_chartNetPage->pushB(snapshot.hostNetTxPerSec / 1024.0);
        }
        int rttRows = 0;
        double rttSum = 0.0;
        for (const ConnectionRow &conn2 : snapshot.connections) {
            if (conn2.hasTcpDiag && (conn2.state == QStringLiteral("ESTABLISHED")
                                     || conn2.rttUsec > 0)) {
                rttSum += static_cast<double>(conn2.rttUsec);
                ++rttRows;
            }
        }
        if (m_chartConnRtt != nullptr && rttRows > 0) {
            m_chartConnRtt->push(rttSum / rttRows / 1000.0);
        }
    }

    updateOverviewText(snapshot);

    m_memDetail->setText(QStringLiteral("RSS      %1\nVirtual  %2\nSwap     %3\nShared   %4\noom      %5")
                             .arg(formatMemoryKb(snapshot.rssKb),
                                  formatMemoryKb(snapshot.vmsKb),
                                  formatMemoryKb(snapshot.swapKb),
                                  formatMemoryKb(snapshot.sharedKb),
                                  snapshot.focusOom.score >= 0
                                      ? QStringLiteral("score %1  adj %2")
                                            .arg(snapshot.focusOom.score)
                                            .arg(snapshot.focusOom.scoreAdj)
                                      : QStringLiteral("--")));
    // Memory-page tiles + used/available history (M61i); used is
    // total - available (the snapshot does not split cache yet).
    m_memTileTotal->setText(formatMemoryKb(snapshot.hostMemTotalKb));
    m_memTileAvail->setText(formatMemoryKb(snapshot.hostMemAvailableKb));
    m_memTileUsed->setText(
        formatMemoryKb(snapshot.hostMemTotalKb > snapshot.hostMemAvailableKb
                           ? snapshot.hostMemTotalKb
                                 - snapshot.hostMemAvailableKb
                           : 0));
    m_memTileRss->setText(formatMemoryKb(snapshot.rssKb));
    if (m_chartMemPage != nullptr && snapshot.hostMemTotalKb > 0
        && snapshot.hostMemAvailableKb > 0) {
        m_chartMemPage->push(
            static_cast<double>(snapshot.hostMemTotalKb
                                - snapshot.hostMemAvailableKb)
            / (1024.0 * 1024.0));
        m_chartMemPage->pushB(
            static_cast<double>(snapshot.hostMemAvailableKb)
            / (1024.0 * 1024.0));
    }

    QString net;
    int shown = 0;
    for (const ConnectionRow &conn : snapshot.connections) {
        if (shown >= 200) {
            break;
        }
        QString line = QStringLiteral("%1 %2 -> %3  %4")
                           .arg(conn.proto, conn.local, conn.remote, conn.state);
        if (conn.hasTcpDiag) {
            line += QStringLiteral("\n   rtt %1/%2ms cwnd %3"
                                   " rtx %4/%5 out %6 in %7 (%8)")
                        .arg(conn.rttUsec / 1000.0, 0, 'f', 2)
                        .arg(conn.rttVarUsec / 1000.0, 0, 'f', 1)
                        .arg(conn.cwnd)
                        .arg(conn.retransmits)
                        .arg(conn.totalRetrans)
                        .arg(formatBytesCompact(conn.bytesAcked),
                             formatBytesCompact(conn.bytesReceived),
                             conn.congestion);
            QString markers;
            if (conn.retransDelta > 0) {
                markers += QStringLiteral("rtx+%1").arg(conn.retransDelta);
            }
            if (conn.skDrops > 0) {
                if (!markers.isEmpty()) {
                    markers += QStringLiteral("  ");
                }
                markers +=
                    QStringLiteral("skdrop %1").arg(conn.skDrops);
                if (conn.skdropDelta > 0) {
                    markers += QStringLiteral(" (+%1)").arg(
                        conn.skdropDelta);
                }
            }
            if (!markers.isEmpty()) {
                line += QStringLiteral("\n   %1").arg(markers);
            }
        }
        net += line + QLatin1Char('\n');
        ++shown;
    }
    m_net->setText(net.isEmpty() ? QStringLiteral("no connections") : net);

    QString endpointText;
    int epCount = 0;
    for (const EndpointRow &entry : snapshot.endpoints) {
        if (epCount >= 40) {
            endpointText += QStringLiteral("...\n");
            break;
        }
        QString line = QStringLiteral("%1 %2:%3  %4")
                           .arg(entry.proto, entry.addr)
                           .arg(entry.port)
                           .arg(entry.exposure);
        if (!entry.service.isEmpty()) {
            line += QStringLiteral("  [%1]").arg(entry.service);
        }
        if (entry.backlog > 0) {
            line += QStringLiteral("  backlog %1").arg(entry.backlog);
        }
        endpointText += line + QLatin1Char('\n');
        ++epCount;
    }
    m_endpoints->setText(endpointText.isEmpty() ? QStringLiteral("none")
                                                : endpointText);

    // Endpoints-page tiles (M61s): exposure split + db detection.
    {
        int publicCount = 0;
        int localCount = 0;
        int dbCount = 0;
        for (const EndpointRow &entry : snapshot.endpoints) {
            if (entry.exposure == QStringLiteral("public")) {
                ++publicCount;
            } else if (entry.exposure == QStringLiteral("local")) {
                ++localCount;
            }
            if (entry.database) {
                ++dbCount;
            }
        }
        m_epTileTotal->setText(QString::number(snapshot.endpoints.size()));
        m_epTilePublic->setText(QString::number(publicCount));
        m_epTilePublic->setStyleSheet(
            publicCount > 0
                ? QStringLiteral("color: %1;").arg(ui_theme::warn())
                : QStringLiteral("color: %1;").arg(ui_theme::text()));
        m_epTileLocal->setText(QString::number(localCount));
        m_epTileDb->setText(QString::number(dbCount));
    }

    m_instrumentation->setText(
        snapshot.instrumentation.isEmpty()
            ? QStringLiteral("no agent detected")
            : snapshot.instrumentation.join(QStringLiteral(", ")));

    // Instrumentation-page tiles (M61u): agent presence by family.
    if (snapshot.instrumentation.isEmpty()) {
        m_insTileAgents->setText(QStringLiteral("0"));
        m_insTileDd->setText(QStringLiteral("—"));
        m_insTileOtel->setText(QStringLiteral("—"));
        m_insTileOther->setText(QStringLiteral("0"));
    } else {
        int other = 0;
        bool hasDd = false;
        bool hasOtel = false;
        for (const QString &agent : snapshot.instrumentation) {
            if (agent == QStringLiteral("datadog")) {
                hasDd = true;
            } else if (agent == QStringLiteral("opentelemetry")) {
                hasOtel = true;
            } else {
                ++other;
            }
        }
        m_insTileAgents->setText(
            QString::number(snapshot.instrumentation.size()));
        m_insTileDd->setText(hasDd ? QStringLiteral("yes")
                                   : QStringLiteral("—"));
        m_insTileDd->setStyleSheet(
            QStringLiteral("color: %1;").arg(
                hasDd ? ui_theme::ok() : ui_theme::text()));
        m_insTileOtel->setText(hasOtel ? QStringLiteral("yes")
                                       : QStringLiteral("—"));
        m_insTileOtel->setStyleSheet(
            QStringLiteral("color: %1;").arg(
                hasOtel ? ui_theme::ok() : ui_theme::text()));
        m_insTileOther->setText(QString::number(other));
    }

    QString dbText;
    for (const EndpointRow &entry : snapshot.endpoints) {
        if (!entry.database) {
            continue;
        }
        dbText += QStringLiteral("listen %1 %2:%3 (%4)\n")
                      .arg(entry.proto, entry.addr)
                      .arg(entry.port)
                      .arg(entry.service);
    }
    for (const QString &connection : snapshot.dbConnections) {
        dbText += QStringLiteral("conn   %1\n").arg(connection);
    }
    m_databases->setText(dbText.isEmpty()
                             ? QStringLiteral("no database activity")
                             : dbText);

    QString listen;
    int listenCount = 0;
    for (const QString &endpoint : snapshot.listeningPorts) {
        if (listenCount >= 20) {
            listen += QStringLiteral("...\n");
            break;
        }
        listen += endpoint + QLatin1Char('\n');
        ++listenCount;
    }
    m_listen->setText(listen.isEmpty() ? QStringLiteral("none") : listen);

    QString states;
    for (const QPair<QString, int> &pair : snapshot.socketStateCounts) {
        states += QStringLiteral("%1  %2\n").arg(pair.first, -12).arg(pair.second);
    }
    m_states->setText(states.isEmpty() ? QStringLiteral("none") : states);

    QString ifaces;
    for (const InterfaceRow &row : snapshot.interfaces) {
        ifaces += QStringLiteral("%1 rx %2  tx %3\n")
                      .arg(row.name, -10)
                      .arg(formatRate(row.rxPerSec), formatRate(row.txPerSec));
    }
    m_ifaces->setText(ifaces.isEmpty() ? QStringLiteral("--") : ifaces);

    if (m_talkers != nullptr) {
        if (!m_osProcessNet) {
            m_talkerSummary->setText(unsupportedOsText(QStringLiteral("talkers")));
            m_talkers->setText(unsupportedOsText(QStringLiteral("talkers")));
        } else {
            m_talkerSummary->setText(processNetSummaryText(
                snapshot.processNetTracked,
                snapshot.processNetUnattributed));
            if (snapshot.processNetWarming) {
                m_talkers->setText(QStringLiteral("warming up"));
            } else if (snapshot.processNetTalkers.isEmpty()) {
                m_talkers->setText(QStringLiteral("no tcp traffic"));
            } else {
                QString text;
                for (const ProcessNetTalker &talker
                     : snapshot.processNetTalkers) {
                    text += QStringLiteral("%1 %2  rx %3  tx %4%5\n")
                                .arg(talker.name, -18)
                                .arg(QStringLiteral("(%1)").arg(talker.pid))
                                .arg(formatNetRate(talker.rxPerSec))
                                .arg(formatNetRate(talker.txPerSec))
                                .arg(talker.listenPorts.isEmpty()
                                         ? QString()
                                         : QStringLiteral("  :%1").arg(
                                               formatListenPorts(
                                                   talker.listenPorts)));
                }
                m_talkers->setText(text);
            }
        }
    }

    if (m_procConns != nullptr) {
        m_procConns->setUpdatesEnabled(false);
        m_procConns->clear();
        if (!m_osProcessNet) {
            auto *item = new QTreeWidgetItem(m_procConns);
            item->setText(0, unsupportedOsText(QStringLiteral("connections")));
            item->setForeground(0, QColor(ui_theme::dim()));
            m_procConns->setFirstColumnSpanned(0, QModelIndex(), true);
            m_procConnsNote->setText(
                QStringLiteral("the socket owner is not readable on this OS"));
        } else if (snapshot.processConnections.isEmpty()) {
            auto *item = new QTreeWidgetItem(m_procConns);
            item->setText(0, snapshot.processNetWarming
                                 ? QStringLiteral("warming up")
                                 : QStringLiteral(
                                       "no tcp sockets owned by your user"));
            item->setForeground(0, QColor(ui_theme::dim()));
            m_procConns->setFirstColumnSpanned(0, QModelIndex(), true);
            m_procConnsNote->setText(
                processConnectionsNote(0, snapshot.processNetUnattributed));
        } else {
            for (const ProcessNetConnection &connection
                 : snapshot.processConnections) {
                auto *item = new QTreeWidgetItem(m_procConns);
                item->setText(0, connection.name);
                item->setText(1, QString::number(connection.pid));
                item->setText(2, connection.proto);
                item->setText(3, connection.remote);
                item->setText(4, connection.state);
                item->setText(5, QString::number(connection.count));
                item->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
                item->setTextAlignment(5, Qt::AlignRight | Qt::AlignVCenter);
                if (connection.state == QLatin1String("ESTABLISHED")) {
                    item->setForeground(4, QColor(ui_theme::ok()));
                } else if (connection.state == QLatin1String("LISTEN")) {
                    item->setForeground(4, QColor(ui_theme::muted()));
                }
            }
            m_procConnsNote->setText(processConnectionsNote(
                int(snapshot.processConnections.size()),
                snapshot.processNetUnattributed));
        }
        m_procConns->setUpdatesEnabled(true);
    }

    if (snapshot.tcpHealthAvailable) {
        m_tcpSummary->setText(tcpHealthSummaryText(snapshot.tcpHealth));
        m_tcp->setText(tcpHealthDetailText(snapshot.tcpHealth));
    } else if (!m_osTcpCounters) {
        m_tcpSummary->setText(unsupportedOsText(QStringLiteral("tcp")));
        m_tcp->setText(unsupportedOsText(QStringLiteral("tcp")));
    } else {
        m_tcpSummary->setText(QStringLiteral("warming up"));
        m_tcp->setText(QStringLiteral("--"));
    }

    if (snapshot.cgroupAvailable) {
        const QString leaf = snapshot.cgroupPath.section(QLatin1Char('/'), -1);
        const QString limit =
            snapshot.cgroupMemLimit < 0
                ? QStringLiteral("unlimited")
                : formatMemoryKb(
                      static_cast<unsigned long long>(snapshot.cgroupMemLimit) / 1024);
        QString text = QStringLiteral("cgroup %1  %2\n")
                           .arg(snapshot.cgroupVersion, leaf);
        text += QStringLiteral("memory   %1 / %2\n")
                    .arg(formatMemoryKb(snapshot.cgroupMemUsage / 1024), limit);
        text += QStringLiteral("anon %1  file %2  kernel %3\n")
                    .arg(formatMemoryKb(snapshot.cgroupAnon / 1024),
                         formatMemoryKb(snapshot.cgroupFile / 1024),
                         formatMemoryKb(snapshot.cgroupKernel / 1024));
        text += QStringLiteral("cpu throttled %1 / %2 periods")
                    .arg(snapshot.cgroupThrottled)
                    .arg(snapshot.cgroupPeriods);
        if (snapshot.cgroupHasMemPeak) {
            text += QStringLiteral("\nmemory peak %1")
                        .arg(formatMemoryKb(snapshot.cgroupMemPeakBytes / 1024));
            if (snapshot.cgroupMemLimit > 0) {
                const double row = 100.0
                    * static_cast<double>(snapshot.cgroupMemPeakBytes)
                    / static_cast<double>(snapshot.cgroupMemLimit);
                text += QStringLiteral("  (%1% of max)").arg(row, 0, 'f', 0);
            }
        }
        text += QStringLiteral("\noom events %1  kills %2")
                    .arg(snapshot.cgroupOomEvents)
                    .arg(snapshot.cgroupOomKills);
        if (snapshot.cgroupPidsCurrent >= 0) {
            text += QStringLiteral("\npids  %1 / %2")
                        .arg(snapshot.cgroupPidsCurrent)
                        .arg(snapshot.cgroupPidsMax < 0
                                 ? QStringLiteral("max (unlimited)")
                                 : QString::number(snapshot.cgroupPidsMax));
        }
        m_cgroup->setText(text);
        m_dockTileCgMem->setText(
            formatMemoryKb(snapshot.cgroupMemUsage / 1024));
    } else if (!m_osCgroups) {
        m_cgroup->setText(unsupportedOsText(QStringLiteral("cgroup")));
        m_dockTileCgMem->setText(QStringLiteral("n/a"));
    } else {
        m_cgroup->setText(QStringLiteral("no cgroup stats"));
        m_dockTileCgMem->setText(QStringLiteral("--"));
    }

    if (snapshot.hostAvailable) {
        m_hostCpu->setText(
            snapshot.hostWarming
                ? QStringLiteral("...")
                : QStringLiteral("%1%").arg(qRound(snapshot.hostCpuPercent)));
        m_hostMem->setText(formatMemoryKb(snapshot.hostMemAvailableKb));
        m_hostDisk->setText(formatMemoryKb(snapshot.hostDiskFreeBytes / 1024));
        m_hostNet->setText(QStringLiteral("%1 / %2")
                               .arg(formatRate(snapshot.hostNetRxPerSec),
                                    formatRate(snapshot.hostNetTxPerSec)));
        m_hostLoad->setText(QString::number(snapshot.hostLoad1, 'f', 2));
        if (!snapshot.hostWarming) {
            m_hostCpuStore.push(snapshot.hostCpuPercent);
            if (m_hostCpuSpark != nullptr) {
                m_hostCpuSpark->setValues(m_hostCpuStore.values());
            }
        }
        if (snapshot.kernelLimits.available
            && snapshot.hostStealPercent >= 0.0 && !snapshot.hostWarming) {
            m_stealStore.push(snapshot.hostStealPercent);
        }
    } else {
        for (QLabel *label :
             {m_hostCpu, m_hostMem, m_hostDisk, m_hostNet, m_hostLoad}) {
            label->setText(QStringLiteral("--"));
        }
    }

    QList<WatchdogMetric> watchdog;
    watchdog.append(WatchdogMetric{
        QStringLiteral("cpu"),
        detectAnomaly(m_cpuStore.values(), AnomalyModel::Mad, 3.5)});
    watchdog.append(WatchdogMetric{
        QStringLiteral("rss"),
        detectAnomaly(m_memStore.values(), AnomalyModel::PredictLinear, 3.0)});
    watchdog.append(WatchdogMetric{
        QStringLiteral("host-cpu"),
        detectAnomaly(m_hostCpuStore.values(), AnomalyModel::ZScore, 3.0)});
    if (m_stealStore.size() > 0) {
        watchdog.append(WatchdogMetric{
            QStringLiteral("steal"),
            detectAnomaly(m_stealStore.values(), AnomalyModel::Mad, 3.5)});
    }
    m_watchdog->setText(watchdogText(watchdog));

    m_runtime->setText(runtimeSummaryText(snapshot.runtime)
                       + QStringLiteral("\n")
                       + runtimeDetailText(snapshot.runtime));

    ForecastResult cpuForecast =
        forecastCrossing(m_cpuStore.values(), 90.0, 60);
    cpuForecast.name = QStringLiteral("cpu");
    ForecastResult hostForecast =
        forecastCrossing(m_hostCpuStore.values(), 90.0, 60);
    hostForecast.name = QStringLiteral("host-cpu");
    m_forecast->setText(forecastText(cpuForecast, hostForecast));
    m_insights->setText(
        watchdogInsightsText(watchdog, {cpuForecast, hostForecast}));

    m_profileSummary->setText(profileSummaryText(snapshot.profile));
    m_profileThreads->setText(profileThreadsText(snapshot.profile));
    m_profileOffCpu->setText(profileOffCpuText(snapshot.profile));
    m_profileMemory->setText(profileMemoryText(snapshot.profile));

    // Profiles-page tiles (M61y): thread counts, cpu and pss totals;
    // gated OSes keep profile.available false -> honest dashes.
    if (snapshot.profile.available && !snapshot.profile.warming) {
        m_profTileThreads->setText(
            QString::number(snapshot.profile.threadCount));
        m_profTileCpu->setText(
            QStringLiteral("%1").arg(snapshot.profile.totalCpuPercent,
                                     0, 'f', 1));
        m_profTileOffCpu->setText(
            QString::number(snapshot.profile.waitChannels.size()));
        m_profTilePss->setText(QStringLiteral("%1").arg(
            snapshot.profile.totalPssBytes / 1048576.0, 0, 'f', 1));
        if (m_chartProfile != nullptr) {
            m_chartProfile->push(snapshot.profile.totalCpuPercent);
        }
    } else {
        m_profTileThreads->setText(QStringLiteral("--"));
        m_profTileCpu->setText(QStringLiteral("--"));
        m_profTileOffCpu->setText(QStringLiteral("--"));
        m_profTilePss->setText(QStringLiteral("--"));
    }

    DiskSnapshot disk;
    disk.disks = snapshot.disks;
    disk.pressure = snapshot.ioPressure;
    disk.intervalMs = snapshot.diskIntervalMs;
    disk.available = snapshot.disksAvailable;
    disk.warming = snapshot.disksWarming;
    m_diskSummary->setText(diskSummaryText(disk));

    if (snapshot.ioPressureAvailable) {
        m_diskPressure->setText(
            QStringLiteral("io some %1 / %2 / %3   full %4 / %5 / %6")
                .arg(snapshot.ioPressure.someAvg10, 0, 'f', 2)
                .arg(snapshot.ioPressure.someAvg60, 0, 'f', 2)
                .arg(snapshot.ioPressure.someAvg300, 0, 'f', 2)
                .arg(snapshot.ioPressure.fullAvg10, 0, 'f', 2)
                .arg(snapshot.ioPressure.fullAvg60, 0, 'f', 2)
                .arg(snapshot.ioPressure.fullAvg300, 0, 'f', 2));
    } else if (!m_osPsi) {
        m_diskPressure->setText(unsupportedOsText(QStringLiteral("psi")));
    } else {
        m_diskPressure->setText(QStringLiteral("not available"));
    }

    m_disks->clear();
    for (const DiskRow &row : snapshot.disks) {
        auto *item = new QTreeWidgetItem();
        item->setText(0, row.name);
        item->setText(1, QString::number(row.readPerSec, 'f', 1));
        item->setText(2, QString::number(row.writePerSec, 'f', 1));
        item->setText(3, QString::number(row.readKbPerSec, 'f', 0));
        item->setText(4, QString::number(row.writeKbPerSec, 'f', 0));
        item->setText(5, QString::number(row.readAwaitMs, 'f', 1));
        item->setText(6, QString::number(row.utilPercent, 'f', 1));
        for (int col = 1; col < 7; ++col) {
            item->setTextAlignment(col, Qt::AlignRight | Qt::AlignVCenter);
        }
        if (row.utilPercent >= 80.0) {
            item->setForeground(0, QColor(QStringLiteral("#d1685f")));
        } else if (row.utilPercent >= 50.0) {
            item->setForeground(0, QColor(QStringLiteral("#d8b25f")));
        }
        m_disks->addTopLevelItem(item);
    }

    m_hostInfoSummary->setText(hostInfoSummaryText(snapshot.hostInfo));
    m_hostPlatform->setText(hostInfoPlatformText(snapshot.hostInfo));
    m_hostCpuInfo->setText(hostInfoCpuText(snapshot.hostInfo));
    m_hostFilesystems->setText(hostInfoFilesystemsText(snapshot.hostInfo));
    m_hostNetwork->setText(hostInfoNetworkText(snapshot.hostInfo));

    {
        const linuxproc::KernelLimits &limits = snapshot.kernelLimits;
        if (limits.available) {
            QString kernelText =
                QStringLiteral("fd %1 / %2%3\n")
                    .arg(limits.fdAllocated)
                    .arg(limits.fdMax)
                    .arg(limits.fdPressure ? QStringLiteral("  !! FD pressure")
                                            : QString());
            kernelText +=
                QStringLiteral("somaxconn %1  cc %2\n")
                    .arg(limits.somaxconn)
                    .arg(limits.congestion.isEmpty()
                             ? QStringLiteral("--")
                             : limits.congestion);
            kernelText +=
                QStringLiteral("inotify %1  pid_max %2\n")
                    .arg(limits.inotifyWatchesMax)
                    .arg(limits.pidMax);
            kernelText +=
                QStringLiteral("swappiness %1  overcommit %2\n")
                    .arg(limits.swappiness)
                    .arg(limits.overcommit);
            kernelText +=
                QStringLiteral("run %1  blocked %2  steal %3%")
                    .arg(snapshot.hostRun < 0
                             ? QStringLiteral("--")
                             : QString::number(snapshot.hostRun))
                    .arg(snapshot.hostBlocked < 0
                             ? QStringLiteral("--")
                             : QString::number(snapshot.hostBlocked))
                    .arg(snapshot.hostStealPercent < 0.05
                             ? QStringLiteral("0.0")
                             : QString::number(
                                   snapshot.hostStealPercent, 'f', 1));
            m_kernel->setText(kernelText);
        } else {
            m_kernel->setText(unsupportedOsText(QStringLiteral("kernel")));
        }
    }

    if (snapshot.security.available) {
        m_securitySummary->setText(securitySummaryText(snapshot.security));
        m_security->setText(securityDetailText(snapshot.security));
        // Security-page tiles (M61w): exposure + finding counts.
        m_secTileExposure->setText(
            QStringLiteral("%1").arg(snapshot.security.exposure, 0, 'f', 1));
        m_secTileExposure->setStyleSheet(
            QStringLiteral("color: %1;").arg(
                snapshot.security.exposure >= 7.5 ? ui_theme::crit()
                : snapshot.security.exposure >= 2.5 ? ui_theme::warn()
                                                    : ui_theme::text()));
        m_secTileFindings->setText(
            QString::number(snapshot.security.exposedCount));
    } else if (!m_osSecurity) {
        m_securitySummary->setText(unsupportedOsText(QStringLiteral("security")));
        m_security->setText(unsupportedOsText(QStringLiteral("security")));
        m_secTileExposure->setText(QStringLiteral("n/a"));
        m_secTileFindings->setText(QStringLiteral("n/a"));
    } else {
        m_securitySummary->setText(QStringLiteral("--"));
        m_security->setText(QStringLiteral("--"));
        m_secTileExposure->setText(QStringLiteral("--"));
        m_secTileFindings->setText(QStringLiteral("--"));
    }

    m_softwareSummary->setText(sbomSummaryText(snapshot.sbom));
    // Software-page tiles (M61q): package counts + purl families.
    if (snapshot.sbom.available) {
        m_sweTilePkgs->setText(QString::number(
            snapshot.sbom.entries.size()));
        m_sweTileLibs->setText(QString::number(snapshot.sbom.libraryCount));
        m_sweTileResolved->setText(
            QString::number(snapshot.sbom.resolvedCount));
        QSet<QString> fams;
        for (const SbomEntry &entry : snapshot.sbom.entries) {
            const int pkgTag = entry.purl.indexOf(QLatin1Char(':'));
            const int famSlash = entry.purl.indexOf(QLatin1Char('/'),
                                                    pkgTag + 1);
            if (pkgTag >= 0 && famSlash > pkgTag) {
                fams.insert(entry.purl.mid(pkgTag + 1,
                                           famSlash - pkgTag - 1));
            }
        }
        m_sweTileFams->setText(QString::number(fams.size()));
    } else {
        m_sweTilePkgs->setText(QStringLiteral("--"));
        m_sweTileLibs->setText(QStringLiteral("--"));
        m_sweTileResolved->setText(QStringLiteral("--"));
        m_sweTileFams->setText(QStringLiteral("--"));
    }
    m_software->setText(snapshot.sbom.available
                            ? sbomDetailText(snapshot.sbom)
                            : (m_osDpkgSbom ? QStringLiteral("--")
                                            : unsupportedOsText(
                                                  QStringLiteral("sbom"))));

    updateSloPanel(snapshot.slo);

    m_focusDetail->setText(
        QStringLiteral("threads  %1\nfds      %2\nctx sw   %3 vol / %4 invol\n"
                       "io read  %5\nio write %6\nnet tcp  %7")
            .arg(snapshot.focusThreads)
            .arg(snapshot.focusFds < 0 ? QStringLiteral("--")
                                       : QString::number(snapshot.focusFds))
            .arg(snapshot.focusVolCtx)
            .arg(snapshot.focusInvolCtx)
            .arg(formatRate(snapshot.focusIoReadPerSec))
            .arg(formatRate(snapshot.focusIoWritePerSec))
            .arg(!m_osProcessNet
                     ? unsupportedOsText(QStringLiteral("processNet"))
                     : (snapshot.focusNetRxPerSec < 0.0
                            ? QStringLiteral("--")
                            : QStringLiteral("%1 down / %2 up")
                                  .arg(formatNetRate(
                                           snapshot.focusNetRxPerSec),
                                       formatNetRate(
                                           snapshot.focusNetTxPerSec)))));

    QString files;
    int fileCount = 0;
    for (const QString &target : snapshot.focusOpenFiles) {
        if (fileCount >= 12) {
            files += QStringLiteral("...\n");
            break;
        }
        files += target + QStringLiteral("\n");
        ++fileCount;
    }
    m_openFiles->setText(files.isEmpty() ? QStringLiteral("--") : files);

    QString deps;
    int depCount = 0;
    for (const QString &lib : snapshot.dependencies) {
        if (depCount >= 60) {
            deps += QStringLiteral("...\n");
            break;
        }
        deps += lib + QLatin1Char('\n');
        ++depCount;
    }
    m_deps->setText(deps.isEmpty() ? QStringLiteral("--") : deps);

    // Dependencies-page tiles (M61r): SBOM resolution quality; all four
    // tiles share the sbom source so the page stays self-consistent.
    if (snapshot.sbom.available) {
        m_depTileLibs->setText(
            QString::number(snapshot.sbom.libraryCount));
        m_depTilePkg->setText(QString::number(snapshot.sbom.entries.size()));
        const int libTotal = qMax(1, snapshot.sbom.libraryCount);
        const int unmapped = qMax(0, snapshot.sbom.libraryCount
                                       - snapshot.sbom.resolvedCount);
        m_depTileUnmapped->setText(QString::number(unmapped));
        m_depTileRatio->setText(
            QStringLiteral("%1%").arg(
                100.0 * snapshot.sbom.resolvedCount / libTotal, 0, 'f', 0));
    } else {
        m_depTileLibs->setText(QStringLiteral("--"));
        m_depTilePkg->setText(QStringLiteral("--"));
        m_depTileUnmapped->setText(QStringLiteral("--"));
        m_depTileRatio->setText(QStringLiteral("--"));
    }

    m_lastProcessRows = snapshot.processes;
    // One QTreeWidgetItem per process across eleven columns is the most
    // expensive per-tick rebuild in the console; while another page is on
    // screen it would be rebuilt unseen. The page switch repopulates from
    // m_lastProcessRows (see the currentChanged hook). A hidden panel (tests,
    // before the first show) keeps the old unconditional behaviour.
    if (m_procs != nullptr
        && (!isVisible() || m_views->currentIndex() == m_processesPageIndex)) {
        populateProcessTree(m_lastProcessRows);
    }
}

void DashboardPanel::populateProcessTree(const QList<ProcessRow> &rows) {
    if (m_procs == nullptr) {
        return;
    }
    // The tree is rebuilt every tick; a selected row must survive it or the
    // action buttons would lose their target once per second.
    const int previousPid = selectedProcessPid();
    m_populating = true;
    m_procs->setUpdatesEnabled(false);
    m_procs->clear();
    QList<QTreeWidgetItem *> byDepth;
    QList<QTreeWidgetItem *> allItems;
    QSet<int> present;

    // "healthy only" (M75): keep breaching rows plus their ancestors so the
    // tree still reads as a tree, and say so instead of showing an empty box
    // when everything is quiet.
    QVector<bool> keep(rows.size(), false);
    if (m_procFilterActive) {
        QVector<int> parent(rows.size(), -1);
        QVector<int> stack;
        for (int i = 0; i < rows.size(); ++i) {
            while (!stack.isEmpty()
                   && rows.at(stack.last()).depth >= rows.at(i).depth) {
                stack.removeLast();
            }
            parent[i] = stack.isEmpty() ? -1 : stack.last();
            stack.append(i);
        }
        for (int i = 0; i < rows.size(); ++i) {
            const double rssGb = rows.at(i).rssKb / (1024.0 * 1024.0);
            if (!processRowBreaches(rows.at(i).cpuPercent, rssGb,
                                    m_settings.cpuHighPercent,
                                    m_settings.rssWarnGb)) {
                continue;
            }
            for (int j = i; j >= 0; j = parent.at(j)) {
                keep[j] = true;
            }
        }
    }
    int hiddenRows = 0;
    for (int index = 0; index < rows.size(); ++index) {
        const ProcessRow &row = rows.at(index);
        if (m_procFilterActive && !keep.at(index)) {
            ++hiddenRows;
            continue;
        }
        auto *item = new QTreeWidgetItem();
        item->setData(0, Qt::UserRole, row.pid);
        item->setText(0, row.name.isEmpty() ? QStringLiteral("pid %1").arg(row.pid)
                                            : row.name);
        item->setText(1, QString::number(row.pid));
        item->setText(2, row.cpuPercent > 0.0
                             ? QStringLiteral("%1%").arg(row.cpuPercent, 0, 'f', 1)
                             : QStringLiteral("--"));
        item->setText(3, formatNetRate(row.netRxPerSec));
        item->setText(4, formatNetRate(row.netTxPerSec));
        item->setText(5, formatNetRate(row.diskReadPerSec));
        item->setText(6, formatNetRate(row.diskWritePerSec));
        item->setText(7, row.threads > 0 ? QString::number(row.threads)
                                         : QStringLiteral("--"));
        item->setText(8, row.fds < 0 ? QStringLiteral("--")
                                     : QString::number(row.fds));
        item->setText(9, row.memory);
        item->setText(10, formatListenPorts(row.listenPorts));
        for (int c = 1; c < 11; ++c) {
            item->setTextAlignment(c, Qt::AlignRight | Qt::AlignVCenter);
        }

        allItems.append(item);
        present.insert(row.pid);

        if (row.depth <= 0 || byDepth.size() < row.depth) {
            m_procs->addTopLevelItem(item);
        } else {
            byDepth.at(row.depth - 1)->addChild(item);
        }
        if (byDepth.size() > row.depth) {
            byDepth.resize(row.depth);
        }
        byDepth.append(item);
    }

    m_collapsedPids.intersect(present);
    for (QTreeWidgetItem *item : allItems) {
        item->setExpanded(
            !m_collapsedPids.contains(item->data(0, Qt::UserRole).toInt()));
        if (previousPid > 0
            && item->data(0, Qt::UserRole).toInt() == previousPid) {
            m_procs->setCurrentItem(item);
        }
    }
    m_populating = false;
    m_procs->setUpdatesEnabled(true);

    if (m_procFilterNote != nullptr) {
        m_procFilterNote->setText(
            m_procFilterActive
                ? QStringLiteral("%1 of %2 rows hidden by HEALTHY ONLY "
                                 "(cpu < %3%, rss < %4 GB)")
                      .arg(hiddenRows)
                      .arg(rows.size())
                      .arg(m_settings.cpuHighPercent, 0, 'f', 0)
                      .arg(m_settings.rssWarnGb, 0, 'f', 1)
                : QString());
    }
}

void DashboardPanel::setDockerSnapshot(const DockerSnapshot &snapshot) {
    m_boardDockerRunning = snapshot.runningCount;
    m_boardInputs.containersRunning = m_boardDockerRunning;
    updateBoardValues();
    const bool engine = snapshot.state == DockerState::Ok
        || snapshot.state == DockerState::Starting;
    m_integrationInputs.dockerEngine = engine;
    m_integrationInputs.dockerAvailable =
        engine || snapshot.state != DockerState::NotInstalled;
    m_integrationInputs.containersRunning = snapshot.runningCount;
    updateIntegrations();
    // Container-page tiles (M63): running/issues/total; issues colored
    // red while nonzero, back to the palette text when clear.
    m_dockTileRun->setText(QString::number(snapshot.runningCount));
    m_dockTileIssues->setText(QString::number(snapshot.issueCount));
    m_dockTileIssues->setStyleSheet(
        snapshot.issueCount > 0
            ? QStringLiteral("color: %1;").arg(ui_theme::crit())
            : QStringLiteral("color: %1;").arg(ui_theme::text()));
    m_dockTileTotal->setText(QString::number(snapshot.containers.size()));

    m_lastDocker = snapshot;
    fillDockerTable();

    const QString summary = dockerSummaryText(snapshot);
    const QString details = dockerDetailText(snapshot);
    QString text = summary;
    if (!details.isEmpty() && details != QStringLiteral("no issues")) {
        text += QStringLiteral("\n") + details;
    }
    m_dockerBaseText = text;
    if (m_docker != nullptr) {
        // The idle line is appended by setIdleContainers, which runs right
        // after this tick; keep the base so a re-render never loses it.
        const QString combined =
            m_idleSummary.isEmpty()
                ? text
                : (text.isEmpty() ? m_idleSummary
                                  : text + QStringLiteral("\n") + m_idleSummary);
        m_docker->setText(combined.isEmpty() ? QStringLiteral("--")
                                             : combined);
    }

    if (m_chartDocker != nullptr
        && (snapshot.state == DockerState::Ok
            || snapshot.state == DockerState::Stale)) {
        m_chartDocker->push(static_cast<double>(snapshot.runningCount));
    }

    // Lifecycle picker: an id can vanish between polls (container removed),
    // so the previous choice is restored by id and the verbs disable
    // themselves when nothing is left to act on.
    if (m_containerPick != nullptr) {
        const QString previous = m_containerPick->currentData().toString();
        QSignalBlocker blocker(m_containerPick);
        m_containerPick->clear();
        int restore = -1;
        for (const DockerContainer &container : snapshot.containers) {
            const QString label =
                QStringLiteral("%1 (%2)")
                    .arg(container.name.isEmpty() ? container.id
                                                  : container.name,
                         container.id.left(12));
            m_containerPick->addItem(label, container.id);
            if (!previous.isEmpty() && container.id == previous) {
                restore = m_containerPick->count() - 1;
            }
        }
        if (restore >= 0) {
            m_containerPick->setCurrentIndex(restore);
        }
        const bool usable =
            m_containerPick->count() > 0
            && (snapshot.state == DockerState::Ok
                || snapshot.state == DockerState::Stale);
        for (QPushButton *button :
             {m_containerStart, m_containerStop, m_containerRestart}) {
            if (button != nullptr) {
                button->setEnabled(usable);
            }
        }
        if (m_containerActionsNote != nullptr) {
            m_containerActionsNote->setText(
                usable
                    ? QStringLiteral("start/stop/restart go through the local "
                                     "Docker Engine API; the next poll shows "
                                     "the new state")
                    : QStringLiteral("no container to act on - %1")
                          .arg(dockerSummaryText(snapshot)));
        }
    }
}

void DashboardPanel::setKubeSnapshot(const KubeSnapshot &snapshot) {
    m_boardKubePods = snapshot.totalPods;
    m_boardInputs.kubePods = m_boardKubePods;
    updateBoardValues();
    m_integrationInputs.kubeAvailable = snapshot.state == KubeState::Ok;
    m_integrationInputs.pods = snapshot.totalPods;
    updateIntegrations();
    const QString summary = kubeSummaryText(snapshot);
    m_kubeSummary->setText(summary.isEmpty() ? QStringLiteral("--") : summary);
    if (m_kubeContexts != nullptr) {
        m_kubeContexts->setText(
            kubeContextsText(snapshot.contexts, snapshot.selectedContext));
    }

    // Cluster-page tiles (M64); issues colored red while nonzero.
    m_kubeTilePods->setText(QString::number(snapshot.totalPods));
    m_kubeTileIssues->setText(QString::number(snapshot.issueCount));
    m_kubeTileIssues->setStyleSheet(
        snapshot.issueCount > 0
            ? QStringLiteral("color: %1;").arg(ui_theme::crit())
            : QStringLiteral("color: %1;").arg(ui_theme::text()));
    m_kubeTileDeploys->setText(QString::number(snapshot.deployments.size()));
    if (snapshot.costPods > 0) {
        m_kubeTileCost->setText(formatCostMoney(snapshot.costMonthly));
    } else {
        m_kubeTileCost->setText(QStringLiteral("--"));
    }

    m_kubePods->clear();
    for (const KubePod &pod : snapshot.pods) {
        auto *item = new QTreeWidgetItem();
        item->setText(0, pod.name);
        item->setText(1, pod.ns);
        item->setText(2, pod.phase);
        item->setText(3, QString::number(pod.restarts));
        item->setTextAlignment(3, Qt::AlignRight | Qt::AlignVCenter);
        if (pod.cpuMillis >= 0.0) {
            item->setText(4,
                          QStringLiteral("%1m").arg(pod.cpuMillis, 0, 'f', 0));
            item->setText(
                5, QStringLiteral("%1Mi").arg(
                       pod.memBytes / (1024.0 * 1024.0), 0, 'f', 0));
        } else {
            item->setText(4, QStringLiteral("--"));
            item->setText(5, QStringLiteral("--"));
        }
        item->setTextAlignment(4, Qt::AlignRight | Qt::AlignVCenter);
        item->setTextAlignment(5, Qt::AlignRight | Qt::AlignVCenter);
        if (kubePodIsIssue(pod)) {
            item->setForeground(0, QColor(QStringLiteral("#d1685f")));
        }
        m_kubePods->addTopLevelItem(item);
    }

    m_kubeDeploys->clear();
    for (const KubeDeployment &deployment : snapshot.deployments) {
        auto *item = new QTreeWidgetItem();
        item->setText(0, deployment.name);
        item->setText(1, deployment.ns);
        item->setText(2, QStringLiteral("%1/%2")
                            .arg(deployment.available)
                            .arg(deployment.desired));
        item->setTextAlignment(2, Qt::AlignRight | Qt::AlignVCenter);
        if (kubeDeploymentIsIssue(deployment)) {
            item->setForeground(0, QColor(QStringLiteral("#d1685f")));
        }
        m_kubeDeploys->addTopLevelItem(item);
    }

    const bool haveData =
        snapshot.state == KubeState::Ok || snapshot.stale;
    if (haveData && m_chartKube != nullptr) {
        m_chartKube->push(static_cast<double>(snapshot.totalPods));
    }
    const QString events =
        haveData ? kubeEventsText(snapshot) : kubeSummaryText(snapshot);
    m_kubeEvents->setText(events.isEmpty() ? QStringLiteral("--") : events);

    m_kubeDiagnosis->setText(haveData ? kubeDiagnosisText(snapshot.diagnoses)
                                      : QStringLiteral("--"));
    m_kubeTimeline->setText(haveData ? kubeTimelineText(snapshot.timeline)
                                     : QStringLiteral("--"));
    m_deprecations->setText(
        haveData ? deprecationSummaryText(snapshot.deprecations)
                       + QStringLiteral("\n")
                       + deprecationDetailText(snapshot.deprecations)
                 : QStringLiteral("--"));
    m_nodes->setText(haveData ? kubeNodesText(snapshot.nodes)
                              : QStringLiteral("--"));

    // --- Cost page (M81): OpenCost-style requests pricing. The estimate is
    // recomputed from the live request set each poll, so the tiles, the
    // split and the history line always describe the same cluster state.
    const bool priced = haveData && snapshot.costPods > 0;
    if (priced) {
        m_costTileMonthly->setText(formatCostMoney(snapshot.costMonthly));
        m_costTileHourly->setText(
            formatCostMoney(snapshot.costMonthly / kCostHoursPerMonth));
    } else {
        m_costTileMonthly->setText(QStringLiteral("--"));
        m_costTileHourly->setText(QStringLiteral("--"));
    }
    m_costTileCpuEff->setText(snapshot.costCpuEfficiency < 0.0
                                  ? QStringLiteral("--")
                                  : formatCostShare(snapshot.costCpuEfficiency));
    m_costTileCpuEff->setStyleSheet(
        QStringLiteral("color: %1;")
            .arg(snapshot.costCpuEfficiency < 0.0
                     ? ui_theme::muted()
                     : snapshot.costCpuEfficiency < 0.30 ? ui_theme::crit()
                     : snapshot.costCpuEfficiency < 0.60 ? ui_theme::warn()
                                                        : ui_theme::ok()));
    m_costTileMemEff->setText(snapshot.costMemEfficiency < 0.0
                                  ? QStringLiteral("--")
                                  : formatCostShare(snapshot.costMemEfficiency));
    m_costTileMemEff->setStyleSheet(
        QStringLiteral("color: %1;")
            .arg(snapshot.costMemEfficiency < 0.0
                     ? ui_theme::muted()
                     : snapshot.costMemEfficiency < 0.30 ? ui_theme::crit()
                     : snapshot.costMemEfficiency < 0.60 ? ui_theme::warn()
                                                        : ui_theme::ok()));

    auto line = [](const QString &label, const QString &value) {
        return QStringLiteral("<span style=\"color:%1;\">%2</span> %3")
            .arg(ui_theme::dim(),
                 label.leftJustified(10, QLatin1Char(' ')), value);
    };
    auto dimText = [](const QString &text) {
        return QStringLiteral("<span style=\"color:%1;\">%2</span>")
            .arg(ui_theme::dim(), text);
    };
    auto valueText = [](const QString &text) {
        return QStringLiteral("<span style=\"color:%1;\">%2</span>")
            .arg(ui_theme::text(), text);
    };

    if (priced) {
        const QString cpuShare =
            snapshot.costMonthly > 0.0
                ? formatCostShare(snapshot.costCpuMonthly
                                  / snapshot.costMonthly)
                : QStringLiteral("--");
        const QString memShare =
            snapshot.costMonthly > 0.0
                ? formatCostShare(snapshot.costMemMonthly
                                  / snapshot.costMonthly)
                : QStringLiteral("--");
        QString allocation;
        allocation += line(
            QStringLiteral("estimate"),
            valueText(formatCostMoney(snapshot.costMonthly))
                + dimText(QStringLiteral(" /month  (")
                          + formatCostMoney(snapshot.costMonthly
                                            / kCostHoursPerMonth)
                          + QStringLiteral(" /hr)  from declared requests")));
        allocation += QStringLiteral("<br/>")
                      + line(QStringLiteral("cpu"),
                             valueText(formatCostMoney(snapshot.costCpuMonthly))
                                 + dimText(QStringLiteral("  ")
                                           + cpuShare
                                           + QStringLiteral(" of estimate  @ $")
                                           + QString::number(
                                               snapshot.costCpuPerCoreHour, 'f',
                                               6)
                                           + QStringLiteral("/core-hr")));
        allocation += QStringLiteral("<br/>")
                      + line(QStringLiteral("ram"),
                             valueText(formatCostMoney(snapshot.costMemMonthly))
                                 + dimText(QStringLiteral("  ")
                                           + memShare
                                           + QStringLiteral(" of estimate  @ $")
                                           + QString::number(
                                               snapshot.costMemPerGbHour, 'f',
                                               6)
                                           + QStringLiteral("/GB-hr")));
        allocation += QStringLiteral("<br/>")
                      + line(QStringLiteral("priced"),
                             valueText(QStringLiteral("%1 pod(s)")
                                           .arg(snapshot.costPods))
                                 + dimText(QStringLiteral(" across %1 namespace(s)")
                                               .arg(snapshot.costByNamespace
                                                        .size())));
        if (snapshot.costMissingRequests > 0) {
            allocation += QStringLiteral("<br/>")
                          + line(QStringLiteral("requests"),
                                 QStringLiteral(
                                     "<span style=\"color:%1;\">%2 container(s) "
                                     "declare no cpu/memory request - their "
                                     "requests price as 0</span>")
                                     .arg(ui_theme::warn())
                                     .arg(snapshot.costMissingRequests));
        } else {
            allocation += QStringLiteral("<br/>")
                          + line(QStringLiteral("requests"),
                                 QStringLiteral(
                                     "<span style=\"color:%1;\">every container "
                                     "declares cpu and memory requests</span>")
                                     .arg(ui_theme::ok()));
        }
        m_costSummary->setText(allocation);
        m_costWarnings->setText(
            costEfficiencyTextFromRatios(
                snapshot.costCpuEfficiency, snapshot.costMemEfficiency,
                snapshot.costEfficiencyPods, snapshot.costWastedMonthly)
            // Rich text: a plain newline does not break the line in a
            // QLabel(Qt::RichText), and the summary belongs in the same
            // label/value column as the rest of the card.
            + QStringLiteral("<br/>")
            + line(QStringLiteral("sized"),
                   rightSizingSummaryText(snapshot.costRightSizing,
                                          snapshot.costRightSizingPods)));

        if (m_costRightSizing != nullptr) {
            m_costRightSizing->clear();
            if (snapshot.costRightSizing.isEmpty()) {
                auto *item = new QTreeWidgetItem();
                item->setText(0, QStringLiteral("no measured pods"));
                item->setText(1, QStringLiteral("--"));
                item->setText(2, QStringLiteral("--"));
                m_costRightSizing->addTopLevelItem(item);
            } else {
                int shown = 0;
                for (const PodRightSizing &row : snapshot.costRightSizing) {
                    if (shown++ >= 10) {
                        break;
                    }
                    auto *item = new QTreeWidgetItem();
                    item->setText(0, row.ns + QStringLiteral("/") + row.pod);
                    item->setText(1, podRightSizingText(row));
                    item->setText(2,
                                  row.underCpu || row.underMem
                                      ? QStringLiteral("--")
                                      : formatCostMoney(row.monthlySavings));
                    if (row.underCpu || row.underMem) {
                        item->setForeground(
                            1, QBrush(QColor(ui_theme::warn())));
                    }
                    m_costRightSizing->addTopLevelItem(item);
                }
            }
        }

        auto fillTable = [&snapshot](QTreeWidget *tree,
                                     const QList<QPair<QString, double>> &rows) {
            tree->clear();
            if (rows.isEmpty()) {
                auto *item = new QTreeWidgetItem();
                item->setText(0, QStringLiteral("no priced workloads"));
                item->setText(1, QStringLiteral("--"));
                item->setText(2, QStringLiteral("--"));
                tree->addTopLevelItem(item);
                return;
            }
            for (const QPair<QString, double> &entry : rows) {
                auto *item = new QTreeWidgetItem();
                item->setText(0, entry.first);
                item->setText(1, formatCostMoney(entry.second));
                item->setText(
                    2, formatCostShare(snapshot.costMonthly > 0.0
                                           ? entry.second / snapshot.costMonthly
                                           : -1.0));
                item->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
                item->setTextAlignment(2, Qt::AlignRight | Qt::AlignVCenter);
                tree->addTopLevelItem(item);
            }
        };
        fillTable(m_costNamespaces, snapshot.costByNamespace);
        fillTable(m_costWorkloads, snapshot.costTopWorkloads);
    } else {
        m_costSummary->setText(
            dimText(haveData
                        ? QStringLiteral(
                              "no priced workloads - the cluster returned no pod "
                              "requests to allocate")
                        : (summary.isEmpty()
                               ? QStringLiteral("cost pricing needs a reachable "
                                                "cluster")
                               : summary)));
        m_costWarnings->setText(dimText(
            snapshot.costEfficiencyPods > 0
                ? QStringLiteral("efficiency  -- no priced requests to compare "
                                 "against usage")
                : QStringLiteral("efficiency  -- needs pod usage (metrics API) "
                                 "and declared requests")));
        m_costNamespaces->clear();
        m_costWorkloads->clear();
    }
    if (priced && m_chartCost != nullptr) {
        m_chartCost->push(snapshot.costMonthly);
    }
}

void DashboardPanel::setServicesSnapshot(const ServicesSnapshot &snapshot) {
    m_integrationInputs.services = snapshot.available;
    m_integrationInputs.serviceUnits = snapshot.units.size();
    m_integrationInputs.serviceFailed = snapshot.failedCount;
    updateIntegrations();
    // Services-page tiles (M61n): running/failed/units/changes; failed
    // red while > 0, honest "--" until the SCM/systemd sample lands.
    if (snapshot.available) {
        m_svcTileRunning->setText(QString::number(snapshot.runningCount));
        m_svcTileFailed->setText(QString::number(snapshot.failedCount));
        m_svcTileFailed->setStyleSheet(
            snapshot.failedCount > 0
                ? QStringLiteral("color: %1;").arg(ui_theme::crit())
                : QStringLiteral("color: %1;").arg(ui_theme::text()));
        m_svcTileUnits->setText(QString::number(snapshot.units.size()));
        m_svcTileChanges->setText(QString::number(snapshot.changes.size()));
    } else {
        m_svcTileRunning->setText(QStringLiteral("--"));
        m_svcTileFailed->setText(QStringLiteral("--"));
        m_svcTileUnits->setText(QStringLiteral("--"));
        m_svcTileChanges->setText(QStringLiteral("--"));
    }

    m_servicesSummary->setText(servicesSummaryText(snapshot));

    QString text;
    int count = 0;
    for (const UnitRow &row : snapshot.units) {
        const bool failed = row.active == QStringLiteral("failed")
                            || row.sub == QStringLiteral("failed");
        const bool running = row.active == QStringLiteral("active")
                             && row.sub == QStringLiteral("running");
        if (!failed && !running) {
            continue;
        }
        text += QStringLiteral("%1%2  %3/%4\n")
                    .arg(failed ? QStringLiteral("! ") : QStringLiteral("  "),
                         row.name, row.active, row.sub);
        if (++count >= 40) {
            text += QStringLiteral("...\n");
            break;
        }
    }
    if (text.isEmpty()) {
        text = snapshot.available ? QStringLiteral("no services")
                                  : QStringLiteral("--");
    }
    m_services->setText(text);

    m_servicesChanges->setText(snapshot.available
                                   ? servicesChangesText(snapshot.changes)
                                   : QStringLiteral("--"));

    // M78 restart picker: fill from every unit the sampler knows about,
    // restore the previous choice by name, disable when there is nothing
    // to restart.
    if (m_servicePick != nullptr) {
        const QString previous = m_servicePick->currentText();
        QSignalBlocker blocker(m_servicePick);
        m_servicePick->clear();
        for (const UnitRow &row : snapshot.units) {
            m_servicePick->addItem(row.name);
        }
        if (!previous.isEmpty()) {
            const int restore = m_servicePick->findText(previous);
            if (restore >= 0) {
                m_servicePick->setCurrentIndex(restore);
            }
        }
        const bool usable = snapshot.available && m_servicePick->count() > 0;
        if (m_serviceRestart != nullptr) {
            m_serviceRestart->setEnabled(usable);
        }
        if (m_serviceActionsNote != nullptr) {
            m_serviceActionsNote->setText(
                usable
                    ? (m_osName == QStringLiteral("windows")
                           ? QStringLiteral("restart stops and starts the "
                                            "service through the Windows "
                                            "service manager")
                           : m_osName == QStringLiteral("macos")
                                 ? QStringLiteral("restart uses launchctl "
                                                  "kickstart -k for the "
                                                  "selected label")
                                 : QStringLiteral("restart uses systemctl "
                                                  "restart for the selected "
                                                  "unit"))
                    : QStringLiteral("no unit list from %1 (%2)")
                          .arg(m_osName == QStringLiteral("windows")
                                   ? QStringLiteral("the service manager")
                                   : QStringLiteral("the supervisor"),
                               snapshot.errorMessage.isEmpty()
                                   ? QStringLiteral("waiting for the first "
                                                    "sample")
                                   : snapshot.errorMessage));
        }
    }
}

void DashboardPanel::setJournalSnapshot(const JournalSnapshot &snapshot) {
    m_integrationInputs.journal = snapshot.available;
    m_integrationInputs.journalLines = snapshot.entries.size();
    updateIntegrations();
    // Logs-page tiles + volume history (M61o); honest "--" until the
    // journal sample lands, "n/a" on OSes without a journal.
    if (snapshot.available) {
        const int lines = snapshot.entries.size();
        m_logTileEntries->setText(QString::number(lines));
        m_logTileErrors->setText(QString::number(snapshot.errorCount));
        m_logTileErrors->setStyleSheet(
            snapshot.errorCount > 0
                ? QStringLiteral("color: %1;").arg(ui_theme::crit())
                : QStringLiteral("color: %1;").arg(ui_theme::text()));
        if (m_chartLog != nullptr) {
            m_chartLog->push(static_cast<double>(lines));
        }
    } else {
        m_logTileEntries->setText(m_osJournal ? QStringLiteral("--")
                                              : QStringLiteral("n/a"));
        m_logTileErrors->setText(m_osJournal ? QStringLiteral("--")
                                             : QStringLiteral("n/a"));
    }

    m_logsSummary->setText(journalSummaryText(snapshot));
    m_logs->setText(snapshot.available
                        ? journalLogsText(snapshot, 40)
                        : (m_osJournal ? QStringLiteral("--")
                                       : unsupportedOsText(
                                             QStringLiteral("journal"))));
    m_errors->setText(snapshot.available
                          ? journalErrorGroupsText(snapshot.errorGroups)
                          : (m_osJournal ? QStringLiteral("--")
                                         : unsupportedOsText(
                                               QStringLiteral("journal"))));
    // Errors-page tiles (M61p): groups/total/top-group/worst severity.
    if (snapshot.available) {
        int topGroup = 0;
        for (const ErrorGroup &group : snapshot.errorGroups) {
            topGroup = qMax(topGroup, group.count);
        }
        int worstPriority = 7;
        for (const JournalEntry &entry : snapshot.entries) {
            worstPriority = qMin(worstPriority, entry.priority);
        }
        const bool hasEntries = !snapshot.entries.isEmpty();
        m_errTileGroups->setText(QString::number(snapshot.errorGroups.size()));
        m_errTileCount->setText(QString::number(snapshot.errorCount));
        m_errTileCount->setStyleSheet(
            snapshot.errorCount > 0
                ? QStringLiteral("color: %1;").arg(ui_theme::crit())
                : QStringLiteral("color: %1;").arg(ui_theme::text()));
        m_errTileWorst->setText(QString::number(topGroup));
        m_errTileWorst->setStyleSheet(
            QStringLiteral("color: %1;").arg(ui_theme::text()));
        m_errTileRate->setText(hasEntries
                                   ? QString::number(worstPriority)
                                   : QStringLiteral("--"));
        m_errTileRate->setStyleSheet(
            hasEntries
                ? QStringLiteral("color: %1;").arg(
                    worstPriority <= 3 ? ui_theme::crit()
                                       : ui_theme::text())
                : QStringLiteral("color: %1;").arg(ui_theme::text()));
    } else {
        m_errTileGroups->setText(m_osJournal ? QStringLiteral("--")
                                             : QStringLiteral("n/a"));
        m_errTileCount->setText(m_osJournal ? QStringLiteral("--")
                                            : QStringLiteral("n/a"));
        m_errTileWorst->setText(QStringLiteral("--"));
        m_errTileRate->setText(QStringLiteral("--"));
    }

    QStringList messages;
    for (const JournalEntry &entry : snapshot.entries) {
        messages.append(entry.message);
    }
    const LogFacets facets = computeLogFacets(messages);
    m_logTileLevels->setText(
        snapshot.available || !facets.levels.isEmpty()
            ? QString::number(facets.levels.size())
            : QStringLiteral("--"));
    m_logTilePipeline->setText(
        facets.total > 0
            ? QStringLiteral("%1%").arg(
                100.0 * facets.parsed / facets.total, 0, 'f', 0)
            : QStringLiteral("--"));
    m_logPipeline->setText(logPipelineSummaryText(facets)
                           + QStringLiteral("\n")
                           + logPipelineDetailText(facets));

    const SensitiveReport sensitive = scanSensitiveLines(messages);
    m_sensitiveSummary->setText(sensitiveSummaryText(sensitive));
    m_sensitive->setText(sensitiveDetailText(sensitive));

    QList<ThreatEvent> events;
    for (const JournalEntry &entry : snapshot.entries) {
        const ThreatEvent event =
            parseAuthEvent(entry.message, entry.timestampUsec / 1000);
        if (!event.logType.isEmpty()) {
            events.append(event);
        }
    }
    const ThreatReport threats = evaluateThreats(events);
    m_threats->setText(threatSummaryText(threats) + QStringLiteral("\n")
                       + threatDetailText(threats));
    // Security-page THREATS tile (M61w); red while overflow scenarios
    // are firing.
    m_secTileThreats->setText(QString::number(threats.findings.size()));
    m_secTileThreats->setStyleSheet(
        threats.findings.isEmpty()
            ? QStringLiteral("color: %1;").arg(ui_theme::text())
            : QStringLiteral("color: %1;").arg(ui_theme::crit()));
}

void DashboardPanel::setAlerts(const QList<Alert> &alerts) {
    // Silence windows age every tick, so refresh their remaining times here
    // as well as on setSilences.
    updateSilencesPanel();
    const qint64 silenceNow = QDateTime::currentMSecsSinceEpoch();

    // Monitor-status tile counts (gridded per DD status vocabulary:
    // status:critical / status:warning / status:ok live in the agent).
    int crit = 0;
    int warn = 0;
    QSet<QString> nowSeen;
    for (const Alert &alert : alerts) {
        const QString key = alert.id.isEmpty()
            ? QStringLiteral("%1/%2").arg(alert.title, alert.severity)
            : alert.id;
        nowSeen.insert(key);
        if (alert.severity.compare(QLatin1String("critical"),
                                   Qt::CaseInsensitive) == 0
            || alert.severity.compare(QLatin1String("high"),
                                      Qt::CaseInsensitive) == 0) {
            ++crit;
        } else {
            ++warn;
        }
    }
    m_alOpen->setText(QString::number(alerts.size()));
    m_alCrit->setText(QString::number(crit));
    m_alWarn->setText(QString::number(warn));
    m_alCrit->setStyleSheet(
        crit > 0 ? QStringLiteral("color: %1;").arg(ui_theme::crit())
                 : QStringLiteral("color: %1;").arg(ui_theme::text()));
    m_alWarn->setStyleSheet(
        warn > 0 ? QStringLiteral("color: %1;").arg(ui_theme::warn())
                 : QStringLiteral("color: %1;").arg(ui_theme::text()));

    // Seen-id diff -> transitions. Appeared alerts count as fired; ids
    // that dropped from the active list count as resolved (AlertEngine
    // maintains active; each call here is one cadence tick).
    const QSet<QString> appeared = nowSeen - m_alertSeen;
    const QSet<QString> vanished = m_alertSeen - nowSeen;
    m_alertSeen = nowSeen;
    const int fired = appeared.size();
    const int resolved = vanished.size();
    m_alertsFired += static_cast<quint64>(fired);
    m_alertsResolved += static_cast<quint64>(resolved);
    m_alResolved->setText(QString::number(m_alertsResolved));

    if (m_chartAlertTrans != nullptr) {
        m_chartAlertTrans->push(static_cast<double>(fired));
        m_chartAlertTrans->pushB(static_cast<double>(resolved));
    }

    // Event timeline: newest first, colored severity, bounded rows.
    QString timeline = m_alertTimeline->text();
    if (timeline == QStringLiteral("--")) {
        timeline.clear();
    }
    const QString stamp =
        QDateTime::fromMSecsSinceEpoch(
            QDateTime::currentMSecsSinceEpoch()).time().toString(
            QStringLiteral("HH:mm"));
    if (!timeline.isEmpty()) {
        timeline.prepend(QStringLiteral("<br/>"));
    }
    if (fired > 0 || resolved > 0) {
        QSet<QString> firedKeys = appeared;
        for (const Alert &alert : alerts) {
            const QString key = alert.id.isEmpty()
                ? QStringLiteral("%1/%2").arg(alert.title, alert.severity)
                : alert.id;
            if (!firedKeys.contains(key) || alert.severity.isEmpty()) {
                continue;
            }
            firedKeys.remove(key);
            const QString sev = alert.severity.toUpper();
            timeline.prepend(
                QStringLiteral(
                    "%1&nbsp;&nbsp;<span style=\"color:%2;\">fired</span>"
                    "&nbsp;&nbsp;<span style=\"color:%3;\">[%4]</span>"
                    "&nbsp;%5&nbsp;%6")
                    .arg(stamp,
                         ui_theme::seriesB(),
                         ui_theme::statusColor(sev),
                         sev,
                         alert.title,
                         alert.detail));
            timeline.prepend(QStringLiteral("<br/>"));
        }
        for (const QString &key : vanished) {
            timeline.prepend(
                QStringLiteral(
                    "%1&nbsp;&nbsp;<span style=\"color:%2;\">resolved</span> "
                    "&nbsp;%3")
                    .arg(stamp,
                         QStringLiteral("#4d9fd6"),
                         key));
            timeline.prepend(QStringLiteral("<br/>"));
        }
    }
    const QStringList rows = timeline.split(QStringLiteral("<br/>"),
                                            Qt::SkipEmptyParts);
    m_alertTimeline->setText(
        rows.isEmpty()
            ? QStringLiteral("no alert activity yet")
            : rows.mid(0, 14).join(QStringLiteral("<br/>")));

    // Active monitor list (behavior + rich-text spans unchanged; the
    // test pins #d1685f severity coloring here). The empty state needs
    // an inline dim color: the #ddAlerts QSS rule was removed in the
    // M60 restyle so severity spans stay colorized.
    if (alerts.isEmpty()) {
        m_alerts->setStyleSheet(
            QStringLiteral("color: %1;").arg(ui_theme::dim()));
        m_alerts->setText(QStringLiteral("no active alerts"));
        return;
    }
    m_alerts->setStyleSheet(QStringLiteral(""));
    m_alerts->setTextFormat(Qt::RichText);
    QString text;
    for (const Alert &alert : alerts) {
        const QString severity = alert.severity.toUpper();
        const QRegularExpression severityWord(
            QStringLiteral("^(HIGH|CRIT|WARN|MEDIUM|LOW)$"));
        const bool known = severityWord.match(severity).hasMatch();
        const QString marker = known
            ? QStringLiteral("<span style=\"color:%1;\">[%2]</span>")
                .arg(ui_theme::statusColor(severity), severity)
            : QStringLiteral("[%1]").arg(severity);
        // A live silence mutes the outbound paths but the breach is
        // still real, so the row keeps its severity and gains the window.
        const SilenceRule *silence =
            activeSilenceFor(m_silences, alert.id, silenceNow);
        const QString quiet = silence == nullptr
            ? QString()
            : QStringLiteral("&nbsp;&nbsp;<span style=\"color:%1;\">"
                             "[silenced %2]</span>")
                  .arg(ui_theme::muted(),
                       formatSilenceRemaining(silence->endsAtMs - silenceNow));
        const QString runbook =
            alert.runbook.isEmpty()
                ? QString()
                : QStringLiteral("&nbsp;&nbsp;<a href=\"%1\" "
                                 "style=\"color:%2;\">runbook</a>")
                      .arg(alert.runbook.toHtmlEscaped(), ui_theme::accent());
        text += QStringLiteral("%1 %2&nbsp;&nbsp;%3%5%4<br/>")
                    .arg(marker, alert.title, alert.detail, quiet, runbook);
    }
    m_alerts->setText(text);
}

void DashboardPanel::setFleetSnapshot(const FleetStatus &status) {
    m_integrationInputs.fleet = !status.peers.isEmpty();
    m_integrationInputs.peers = status.peers.size();
    m_integrationInputs.labels = status.selfLabels.size();
    updateIntegrations();
    m_fleet = status;
    updateFleetPanel();
}

void DashboardPanel::setTeamStatus(const TeamStatus &status) {
    m_team = status;
    // The relay's refusal outlives the poll that learned it: a token's scope
    // does not change between reads, and re-pressing the button would only
    // earn the same answer. Turning the feature off forgets it.
    if (!status.enabled || !status.actions) {
        m_teamBlocked.clear();
        if (m_teamActionStatus != nullptr) {
            m_teamActionStatus->clear();
        }
    } else if (!m_teamBlocked.isEmpty()) {
        m_team.actionsBlocked = m_teamBlocked;
    }
    if (m_teamTable == nullptr) {
        return;
    }
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const TeamCounts counts = teamOwnCounts(status);

    m_teamTileMachines->setText(
        status.answered ? QString::number(counts.total) : QStringLiteral("--"));
    m_teamTileOnline->setText(
        status.answered ? QString::number(counts.reporting)
                        : QStringLiteral("--"));
    m_teamTileSilent->setText(
        status.answered ? QString::number(counts.silent) : QStringLiteral("--"));
    m_teamTileSilent->setStyleSheet(
        status.answered && counts.silent > 0
            ? QStringLiteral("color: %1;").arg(ui_theme::crit())
            : QString());
    if (!status.configured) {
        m_teamTileRelay->setText(QStringLiteral("--"));
    } else if (!status.error.isEmpty()) {
        m_teamTileRelay->setText(QStringLiteral("down"));
    } else if (status.answered && status.fetchedAtMs >= 0) {
        m_teamTileRelay->setText(
            timelineAgeText(qMax<qint64>(0, now - status.fetchedAtMs)));
    } else {
        m_teamTileRelay->setText(QStringLiteral("--"));
    }
    m_teamTileRelay->setStyleSheet(
        !status.error.isEmpty() && status.configured
            ? QStringLiteral("color: %1;").arg(ui_theme::crit())
            : QString());

    // --- M161: labels. The combo is rebuilt only when the distinct set
    // changes, for the same reason as the Fleet page: a per-tick rebuild closes
    // the popup under the cursor.
    const QStringList facets = teamLabelFacets(status.machines);
    const QString filterSignature = facets.join(QLatin1Char('\u0001'));
    if (m_teamFilter != nullptr) {
        const bool facetGone = !m_teamFilterValue.isEmpty()
                               && !facets.contains(m_teamFilterValue);
        if (filterSignature != m_teamFilterSignature || facetGone) {
            if (facetGone) {
                m_teamFilterValue.clear();
            }
            m_teamFilterSignature = filterSignature;
            const QSignalBlocker blocker(m_teamFilter);
            m_teamFilter->clear();
            m_teamFilter->addItem(
                QStringLiteral("all machines (%1)").arg(status.machines.size()),
                QString());
            for (const QString &facet : facets) {
                int owners = 0;
                for (const TeamMachine &machine : status.machines) {
                    const int equals = facet.indexOf(QLatin1Char('='));
                    if (teamLabelValue(machine, facet.left(equals))
                        == facet.mid(equals + 1)) {
                        ++owners;
                    }
                }
                m_teamFilter->addItem(
                    QStringLiteral("%1 (%2)").arg(facet).arg(owners), facet);
            }
            const int restored = m_teamFilter->findData(m_teamFilterValue);
            m_teamFilter->setCurrentIndex(restored >= 0 ? restored : 0);
            m_teamFilter->setEnabled(!facets.isEmpty());
        }
    }

    // M169: the grouping picker lists the label KEYS the filtered fleet
    // carries; the silence picker lists the key=value pairs. Both rebuild only
    // when their set changes, so a poll cannot close the popup under the
    // cursor.
    const QStringList labelKeys = teamLabelKeys(status.machines);
    const QString groupSignature = labelKeys.join(QLatin1Char('\u0001'));
    if (m_teamGroup != nullptr) {
        const bool keyGone = !m_teamGroupKey.isEmpty()
                             && !labelKeys.contains(m_teamGroupKey);
        if (groupSignature != m_teamGroupSignature || keyGone) {
            if (keyGone) {
                m_teamGroupKey.clear();
            }
            m_teamGroupSignature = groupSignature;
            const QSignalBlocker blocker(m_teamGroup);
            m_teamGroup->clear();
            m_teamGroup->addItem(QStringLiteral("(none)"), QString());
            for (const QString &key : labelKeys) {
                m_teamGroup->addItem(key, key);
            }
            const int restored = m_teamGroup->findData(m_teamGroupKey);
            m_teamGroup->setCurrentIndex(restored >= 0 ? restored : 0);
            m_teamGroup->setEnabled(!labelKeys.isEmpty());
        }
    }
    if (m_teamSilenceMatcher != nullptr) {
        const QString silenceSignature =
            facets.join(QLatin1Char('\u0001'));
        if (silenceSignature != m_teamSilenceSignature) {
            m_teamSilenceSignature = silenceSignature;
            const QString kept =
                m_teamSilenceMatcher->currentData().toString();
            const QSignalBlocker blocker(m_teamSilenceMatcher);
            m_teamSilenceMatcher->clear();
            for (const QString &facet : facets) {
                m_teamSilenceMatcher->addItem(facet, facet);
            }
            const int restored = m_teamSilenceMatcher->findData(kept);
            m_teamSilenceMatcher->setCurrentIndex(restored >= 0 ? restored : 0);
            m_teamSilenceMatcher->setEnabled(!facets.isEmpty());
        }
    }

    m_teamSummary->setText(teamSummaryText(status, now));
    if (m_teamLabels != nullptr) {
        const QString labelsSummary = teamLabelsSummaryText(status.machines);
        m_teamLabels->setText(
            facets.isEmpty()
                ? QStringLiteral("labels: none - add [fleet] labels.self and the "
                                 "same line on every machine to group this "
                                 "fleet by role, env or team")
                : QStringLiteral("labels: %1").arg(labelsSummary));
    }

    // Self first, then the relay's own order: the star marks the window, and
    // the counters above already left it out. A label filter narrows the table
    // only - the four tiles stay workspace totals, and the note says so.
    QList<TeamMachine> rows;
    const int self = teamSelfIndex(status);
    if (self >= 0) {
        rows.append(status.machines.at(self));
    }
    for (int i = 0; i < status.machines.size(); ++i) {
        if (i != self) {
            rows.append(status.machines.at(i));
        }
    }
    int hidden = 0;
    if (!m_teamFilterValue.isEmpty()) {
        const int equals = m_teamFilterValue.indexOf(QLatin1Char('='));
        const QString key = m_teamFilterValue.left(equals);
        const QString value = m_teamFilterValue.mid(equals + 1);
        QList<TeamMachine> kept;
        for (const TeamMachine &machine : rows) {
            const bool isSelfRow = !status.selfId.isEmpty()
                                   && machine.id == status.selfId;
            if (isSelfRow || teamLabelValue(machine, key) == value) {
                kept.append(machine);
            } else {
                ++hidden;
            }
        }
        rows = kept;
    }
    QString note = teamNoteText(status);
    if (!m_teamFilterValue.isEmpty()) {
        note += QStringLiteral("; the filter %1 shows %2 machine(s) and hides "
                               "%3 - the tiles above are workspace totals")
                    .arg(m_teamFilterValue)
                    .arg(rows.size())
                    .arg(hidden);
    }
    m_teamNote->setText(note);

    const QString keep = m_teamSelectedId;
    m_teamTable->blockSignals(true);
    m_teamTable->clear();
    const auto addMachineRow = [&](const TeamMachine &machine) {
        auto *item = new QTreeWidgetItem(m_teamTable);
        item->setData(0, Qt::UserRole, machine.id);
        item->setText(0, teamRowName(status, machine));
        item->setText(1, teamLabelsText(machine));
        item->setText(2, teamStateCell(status, machine));
        item->setText(3, teamCellCpu(status, machine));
        item->setText(4, teamCellMem(status, machine));
        item->setText(5, teamCellLoad(status, machine));
        item->setText(6, teamCellLastSeen(status, machine));
        item->setText(7, teamCellSource(status, machine));
        if (!machine.labels.isEmpty()) {
            // An owner is the one label with a consequence: it names who is
            // paged, so it reads in the accent colour rather than as trivia.
            const QString owner =
                teamLabelValue(machine, QStringLiteral("owner"));
            item->setForeground(1, QColor(owner.isEmpty() ? ui_theme::muted()
                                                          : ui_theme::accent()));
            item->setToolTip(
                1, owner.isEmpty()
                       ? teamLabelsText(machine)
                       : QStringLiteral("%1 - owner %2")
                             .arg(teamLabelsText(machine), owner));
        }
        for (int column = 3; column <= 6; ++column) {
            item->setTextAlignment(column, Qt::AlignRight | Qt::AlignVCenter);
        }
        QColor nameColor(ui_theme::text());
        if (!status.selfId.isEmpty() && machine.id == status.selfId) {
            nameColor = QColor(ui_theme::accent());
        } else if (machine.duplicate) {
            nameColor = QColor(ui_theme::warn());
        }
        item->setForeground(0, nameColor);
        QColor stateColor(ui_theme::ok());
        if (!status.selfId.isEmpty() && machine.id == status.selfId) {
            stateColor = QColor(ui_theme::muted());
        } else if (teamMachineSilent(status, machine)) {
            stateColor = QColor(ui_theme::crit());
        } else if (machine.state == QLatin1String("suspect")
                   || machine.state == QLatin1String("registered")) {
            stateColor = QColor(ui_theme::warn());
        }
        item->setForeground(2, stateColor);
    };
    const bool hasSelf = self >= 0 && !rows.isEmpty();
    if (m_teamGroupKey.isEmpty()) {
        for (const TeamMachine &machine : rows) {
            addMachineRow(machine);
        }
    } else {
        // This machine stays first and ungrouped (its own row already says
        // what it is); the rest are ordered under their group's header.
        QList<TeamMachine> rest = rows;
        if (hasSelf) {
            addMachineRow(rows.first());
            rest = rows.mid(1);
        }
        for (const TeamGroup &group : teamGroups(rest, m_teamGroupKey)) {
            auto *header = new QTreeWidgetItem(m_teamTable);
            header->setText(0, teamGroupRowText(group));
            header->setForeground(0, QColor(ui_theme::accent()));
            QFont headerFont = m_teamTable->font();
            headerFont.setBold(true);
            header->setFont(0, headerFont);
            header->setFlags(Qt::NoItemFlags);
            m_teamTable->setFirstColumnSpanned(
                m_teamTable->topLevelItemCount() - 1, QModelIndex(), true);
            for (int index : group.members) {
                addMachineRow(rest.at(index));
            }
        }
    }
    if (!keep.isEmpty()) {
        for (int i = 0; i < m_teamTable->topLevelItemCount(); ++i) {
            QTreeWidgetItem *item = m_teamTable->topLevelItem(i);
            if (item->data(0, Qt::UserRole).toString() == keep) {
                m_teamTable->setCurrentItem(item);
                break;
            }
        }
    }
    m_teamTable->blockSignals(false);
    fitTableHeight(m_teamTable, 12);
    updateTeamDetail();

    // Server truth reconciles the optimistic rows: an ack the relay now shows,
    // or a close that took the row out of the queue, supersedes the guess.
    for (auto it = m_teamPending.begin(); it != m_teamPending.end();) {
        const TeamIncident *incident = teamIncidentById(it.key());
        bool superseded = incident == nullptr;
        if (incident != nullptr) {
            superseded = it.value() == QLatin1String("ack")
                ? incident->state == QLatin1String("acknowledged")
                : incident->state == QLatin1String("resolved");
        }
        if (superseded) {
            it = m_teamPending.erase(it);
        } else {
            ++it;
        }
    }
    renderTeamIncidents();
    renderTeamChecks();
    if (m_teamStatusSection != nullptr && m_teamStatusPage != nullptr) {
        m_teamStatusSection->setVisible(m_team.statusPage.configured);
        QStringList lines;
        lines << teamStatusPageSummaryText(m_team.statusPage);
        for (const TeamStatusComponent &component :
             m_team.statusPage.components) {
            lines << QStringLiteral("  ") + teamStatusPageComponentText(component);
        }
        for (const TeamStatusIncident &incident : m_team.statusPage.active) {
            lines << QStringLiteral("  open - %1 (%2)")
                         .arg(incident.title, incident.severity);
        }
        for (const TeamStatusIncident &incident : m_team.statusPage.resolved) {
            lines << QStringLiteral("  resolved - %1%2")
                         .arg(incident.title,
                              incident.duration.isEmpty()
                                  ? QString()
                                  : QStringLiteral(" (%1)").arg(incident.duration));
        }
        m_teamStatusPage->setText(lines.join(QChar('\n')));
    }
    updateTeamActions();
}

void DashboardPanel::setTeamGroup(const QString &key) {
    const QString clean = key.trimmed();
    if (clean == m_teamGroupKey) {
        return;
    }
    m_teamGroupKey = clean;
    if (m_teamGroup != nullptr) {
        const QSignalBlocker blocker(m_teamGroup);
        const int at = m_teamGroup->findData(m_teamGroupKey);
        m_teamGroup->setCurrentIndex(at >= 0 ? at : 0);
    }
    if (m_teamTable != nullptr) {
        setTeamStatus(m_team);
    }
}

void DashboardPanel::updateTeamDetail() {
    if (m_teamDetail == nullptr) {
        return;
    }
    for (const TeamMachine &machine : m_team.machines) {
        if (machine.id == m_teamSelectedId) {
            m_teamDetail->setText(teamMachineDetailText(m_team, machine));
            return;
        }
    }
    m_teamDetail->setText(QStringLiteral("--"));
}

const TeamIncident *DashboardPanel::teamIncidentById(const QString &id) const {
    if (id.isEmpty()) {
        return nullptr;
    }
    for (const TeamIncident &incident : m_team.incidents) {
        if (incident.id == id) {
            return &incident;
        }
    }
    return nullptr;
}

bool DashboardPanel::teamActionsAllowed() const {
    return m_team.configured && m_team.actions
        && m_team.actionsBlocked.isEmpty();
}

void DashboardPanel::renderTeamIncidents() {
    if (m_teamIncidentTable == nullptr) {
        return;
    }
    if (!m_team.incidentsError.isEmpty()) {
        m_teamIncidentSummary->setText(
            QStringLiteral("incident queue unavailable: %1")
                .arg(m_team.incidentsError));
    } else {
        m_teamIncidentSummary->setText(teamIncidentSummaryText(m_team));
    }

    const QList<TeamIncident> rows = teamActiveIncidents(m_team);
    const QString keep = m_teamSelectedIncidentId;
    m_teamIncidentTable->blockSignals(true);
    m_teamIncidentTable->clear();
    for (const TeamIncident &incident : rows) {
        auto *item = new QTreeWidgetItem(m_teamIncidentTable);
        item->setData(0, Qt::UserRole, incident.id);
        QString severity = incident.severity.toUpper();
        if (severity == QLatin1String("CRITICAL")) {
            severity = QStringLiteral("CRIT");
        } else if (severity == QLatin1String("WARNING")) {
            severity = QStringLiteral("WARN");
        }
        item->setText(0, severity);
        item->setText(1, incident.title);
        item->setText(2, teamIncidentMachineName(m_team, incident.machineId));
        QString state = teamIncidentStateCell(m_team, incident);
        const auto pending = m_teamPending.constFind(incident.id);
        if (pending != m_teamPending.constEnd()) {
            state = pending.value() == QLatin1String("ack")
                ? QStringLiteral("ack by you (pending)")
                : QStringLiteral("closed by you (pending)");
        }
        item->setText(3, state);
        item->setText(4,
                      incident.openedAtMs > 0 && m_team.asOfMs >= 0
                          ? timelineAgeText(qMax<qint64>(
                                0, m_team.asOfMs - incident.openedAtMs))
                          : QStringLiteral("--"));
        item->setText(5, incident.owner.isEmpty() ? QStringLiteral("--")
                                                  : incident.owner);
        if (severity == QLatin1String("CRIT")) {
            item->setForeground(0, QColor(ui_theme::crit()));
        } else if (severity == QLatin1String("WARN")) {
            item->setForeground(0, QColor(ui_theme::warn()));
        }
        if (!keep.isEmpty() && incident.id == keep) {
            m_teamIncidentTable->setCurrentItem(item);
        }
    }
    m_teamIncidentTable->blockSignals(false);

    if (rows.isEmpty()) {
        m_teamSelectedIncidentId.clear();
    }
    const TeamIncident *selected =
        teamIncidentById(m_teamSelectedIncidentId);
    m_teamIncidentDetail->setText(
        selected == nullptr ? QStringLiteral("--")
                            : teamIncidentDetailText(m_team, *selected));
}

void DashboardPanel::renderTeamChecks() {
    if (m_teamChecksTable == nullptr) {
        return;
    }
    m_teamChecksSummary->setText(teamCheckSummaryText(m_team));

    const QString keep = m_teamSelectedCheckId;
    m_teamChecksTable->blockSignals(true);
    m_teamChecksTable->clear();
    for (const TeamCheck &check : m_team.checks) {
        auto *item = new QTreeWidgetItem(m_teamChecksTable);
        item->setData(0, Qt::UserRole, check.id);
        item->setText(0, check.name);
        item->setText(1, check.kind);
        const QString state = teamCheckStateText(check);
        item->setText(2, state);
        item->setText(3, teamCheckTargetText(check));
        item->setText(4, teamCheckLastText(m_team, check));
        item->setText(5, teamCheckLatencyText(check));
        item->setText(6, teamCheckCertText(m_team, check));
        if (!check.enabled) {
            item->setForeground(2, QColor(ui_theme::dim()));
        } else if (check.state == QLatin1String("down")) {
            item->setForeground(2, QColor(ui_theme::crit()));
        } else if (check.state == QLatin1String("up")) {
            item->setForeground(2, QColor(ui_theme::ok()));
        } else {
            item->setForeground(2, QColor(ui_theme::warn()));
        }
        const int certDays = teamCheckCertDays(m_team, check);
        if (certDays >= 0 && certDays <= 7) {
            item->setForeground(6, QColor(ui_theme::crit()));
        } else if (certDays >= 0 && certDays <= 30) {
            item->setForeground(6, QColor(ui_theme::warn()));
        }
        if (!keep.isEmpty() && check.id == keep) {
            m_teamChecksTable->setCurrentItem(item);
        }
    }
    m_teamChecksTable->blockSignals(false);

    const TeamCheck *selected = nullptr;
    for (const TeamCheck &check : m_team.checks) {
        if (check.id == m_teamSelectedCheckId) {
            selected = &check;
            break;
        }
    }
    if (selected == nullptr) {
        m_teamSelectedCheckId.clear();
    }
    m_teamChecksDetail->setText(
        selected == nullptr
            ? QStringLiteral(
                  "select a check for its interval, labels and last error")
            : teamCheckDetailText(m_team, *selected));
}

void DashboardPanel::updateTeamActions() {
    if (m_teamAck == nullptr) {
        return;
    }
    const bool allowed = teamActionsAllowed();
    const bool has = teamIncidentById(m_teamSelectedIncidentId) != nullptr;
    const bool pending =
        m_teamPending.contains(m_teamSelectedIncidentId);
    m_teamAck->setEnabled(allowed && has && !pending);
    m_teamClose->setEnabled(allowed && has && !pending);
    m_teamSilence->setEnabled(allowed && has);
    if (m_teamSilenceLabel != nullptr) {
        const bool hasMatcher = m_teamSilenceMatcher != nullptr
                                && m_teamSilenceMatcher->count() > 0;
        m_teamSilenceLabel->setEnabled(allowed && hasMatcher);
        m_teamSilenceLabel->setToolTip(
            allowed
                ? (hasMatcher
                       ? QStringLiteral("mute every machine carrying this label "
                                        "for 30m; two presses")
                       : QStringLiteral("no labels on this fleet - add "
                                        "[fleet] labels.self and the same line "
                                        "on every machine"))
                : teamActionsGateText(m_team));
        if (m_teamLabelSilenceStatus != nullptr
            && !m_teamLabelSilenceStatus->text().startsWith(
                QStringLiteral("not applied:"))
            && !m_teamLabelSilenceStatus->text().startsWith(
                QStringLiteral("silence posted"))) {
            m_teamLabelSilenceStatus->setText(
                !allowed ? teamActionsGateText(m_team)
                         : (hasMatcher
                                ? QStringLiteral("mute every machine carrying "
                                                 "one label for 30m")
                                : QStringLiteral(
                                      "no labels on this fleet - the relay "
                                      "cannot match a label nobody sends")));
        }
    }

    if (!allowed) {
        // A refusal that just arrived names what happened; the gate text would
        // replace that with a description of the state and lose the event.
        if (!m_teamActionStatus->text().startsWith(
                QStringLiteral("not applied:"))) {
            m_teamActionStatus->setText(teamActionsGateText(m_team));
        }
        clearTeamClose();
        return;
    }
    if (!has) {
        m_teamActionStatus->setText(
            QStringLiteral("select an incident to act on it"));
        clearTeamClose();
        return;
    }
    if (m_teamActionStatus->text().isEmpty()) {
        m_teamActionStatus->setText(teamActionsGateText(m_team));
    }
}

void DashboardPanel::armTeamClose(const TeamIncident &incident) {
    m_teamCloseArmedId = incident.id;
    m_teamClose->setText(QStringLiteral("PRESS AGAIN: %1").arg(incident.title));
    m_teamCloseTimer->start();
    m_teamActionStatus->setText(
        QStringLiteral("press again to close %1 - closing is a statement of "
                       "fact; use silence to mute a condition that is still "
                       "true")
            .arg(incident.title));
}

void DashboardPanel::clearTeamClose() {
    m_teamCloseArmedId.clear();
    if (m_teamCloseTimer != nullptr) {
        m_teamCloseTimer->stop();
    }
    if (m_teamClose != nullptr) {
        m_teamClose->setText(QStringLiteral("CLOSE"));
    }
    m_teamLabelSilenceArmed = false;
    if (m_teamSilenceLabel != nullptr) {
        m_teamSilenceLabel->setText(QStringLiteral("SILENCE 30M"));
    }
}

void DashboardPanel::setTeamActionStatus(TeamAction action,
                                         const QString &incidentId, bool ok,
                                         int httpStatus, const QString &detail) {
    if (action == TeamAction::SilenceLabel) {
        const QString reason = detail.isEmpty()
            ? QStringLiteral("the relay refused it")
            : detail;
        if (m_teamLabelSilenceStatus != nullptr) {
            m_teamLabelSilenceStatus->setText(
                ok ? QStringLiteral("silence posted for %1 - the relay's "
                                    "silence list is the truth")
                         .arg(incidentId)
                   : QStringLiteral("not applied: %1").arg(reason));
        }
        if (!ok) {
            if (httpStatus == 403
                && detail.contains(QStringLiteral("token is read-only"))) {
                m_teamBlocked = QStringLiteral("token is read-only");
                m_team.actionsBlocked = m_teamBlocked;
            } else if (httpStatus == 401) {
                m_teamBlocked = QStringLiteral(
                    "this token cannot act (%1) - ingest tokens only report; "
                    "create a write API key in the relay's Settings")
                    .arg(reason);
                m_team.actionsBlocked = m_teamBlocked;
            }
        }
        updateTeamActions();
        return;
    }
    if (ok) {
        if (action == TeamAction::Silence) {
            m_teamActionStatus->setText(QStringLiteral(
                "silence posted - the next read shows what the relay holds"));
        } else if (action == TeamAction::Ack) {
            m_teamActionStatus->setText(QStringLiteral(
                "acknowledged - the next read confirms who holds it"));
        } else {
            m_teamActionStatus->setText(QStringLiteral(
                "closed - the next read shows the queue without it"));
        }
        return;
    }
    m_teamPending.remove(incidentId);
    const QString reason = detail.isEmpty()
        ? QStringLiteral("the relay refused it")
        : detail;
    m_teamActionStatus->setText(
        QStringLiteral("not applied: %1").arg(reason));
    // The relay's own words decide the gate, so the next reader does not have
    // to press the button again to learn the same refusal.
    if (httpStatus == 403 && detail.contains(QStringLiteral("token is read-only"))) {
        m_teamBlocked = QStringLiteral("token is read-only");
        m_team.actionsBlocked = m_teamBlocked;
    } else if (httpStatus == 401) {
        m_teamBlocked = QStringLiteral(
            "this token cannot act (%1) - ingest tokens only report; create a "
            "write API key in the relay's Settings")
            .arg(reason);
        m_team.actionsBlocked = m_teamBlocked;
    }
    renderTeamIncidents();
    updateTeamActions();
}

void DashboardPanel::updateFleetPanel() {
    if (m_fleetTable == nullptr) {
        return;
    }
    const qint64 now = QDateTime::currentMSecsSinceEpoch();

    // --- M159: the filter. The combo is rebuilt only when the distinct set of
    // key=value pairs changes: a per-tick rebuild would close the popup under
    // the user's cursor.
    const QStringList facets = fleetLabelFacets(m_fleet.peers);
    int peerTotal = 0;
    for (const FleetPeer &peer : m_fleet.peers) {
        if (!peer.isSelf) {
            ++peerTotal;
        }
    }
    auto facetCount = [this](const QString &facet) {
        const int equals = facet.indexOf(QLatin1Char('='));
        const QString key = facet.left(equals);
        const QString value = facet.mid(equals + 1);
        int count = 0;
        for (const FleetPeer &peer : m_fleet.peers) {
            if (peer.isSelf) {
                continue;
            }
            for (const QPair<QString, QString> &label : peer.labels) {
                if (label.first == key && label.second == value) {
                    ++count;
                    break;
                }
            }
        }
        return count;
    };
    const QString signature = facets.join(QLatin1Char('\u0001'));
    if (m_fleetFilter != nullptr) {
        const bool facetGone =
            !m_fleetFilterValue.isEmpty()
            && !facets.contains(m_fleetFilterValue);
        if (signature != m_fleetFilterSignature || facetGone) {
            if (facetGone) {
                m_fleetFilterValue.clear();
            }
            m_fleetFilterSignature = signature;
            const QSignalBlocker blocker(m_fleetFilter);
            m_fleetFilter->clear();
            m_fleetFilter->addItem(QStringLiteral("all peers (%1)")
                                       .arg(peerTotal),
                                   QString());
            for (const QString &facet : facets) {
                m_fleetFilter->addItem(
                    QStringLiteral("%1 (%2)").arg(facet).arg(facetCount(facet)),
                    facet);
            }
            const int restored =
                m_fleetFilter->findData(m_fleetFilterValue);
            m_fleetFilter->setCurrentIndex(restored >= 0 ? restored : 0);
            m_fleetFilter->setEnabled(!facets.isEmpty());
        }
    }

    // What the tiles and the summary describe: every peer when no filter is
    // on, otherwise the ones that carry the chosen label. This machine is
    // never hidden - it is the reference point, and the counts already exclude
    // it - but it is also not counted.
    FleetStatus shown = m_fleet;
    int hidden = 0;
    if (!m_fleetFilterValue.isEmpty()) {
        const int equals = m_fleetFilterValue.indexOf(QLatin1Char('='));
        const QString key = m_fleetFilterValue.left(equals);
        const QString value = m_fleetFilterValue.mid(equals + 1);
        QList<FleetPeer> kept;
        for (const FleetPeer &peer : m_fleet.peers) {
            bool match = peer.isSelf;
            for (const QPair<QString, QString> &label : peer.labels) {
                if (label.first == key && label.second == value) {
                    match = true;
                }
            }
            if (match) {
                kept.append(peer);
            } else {
                ++hidden;
            }
        }
        shown.peers = kept;
    }

    const int online = fleetOnlineCount(shown);
    const int down = fleetDownCount(shown);
    const double worst = fleetWorstCpu(shown);
    const double lowest = fleetLowestMemPct(shown);
    int shownPeers = 0;
    for (const FleetPeer &peer : shown.peers) {
        if (!peer.isSelf) {
            ++shownPeers;
        }
    }

    m_fleetTilePeers->setText(peerTotal == 0
                                  ? QStringLiteral("--")
                                  : QStringLiteral("%1 / %2").arg(online).arg(shownPeers));
    m_fleetTileCpu->setText(worst < 0.0
                                ? QStringLiteral("--")
                                : QStringLiteral("%1%").arg(worst, 0, 'f', 0));
    m_fleetTileMem->setText(lowest < 0.0
                                ? QStringLiteral("--")
                                : QStringLiteral("%1% avail").arg(lowest, 0, 'f', 0));
    m_fleetTileDown->setText(shownPeers == 0 ? QStringLiteral("--")
                                             : QString::number(down));
    m_fleetTileDown->setStyleSheet(
        down > 0 ? QStringLiteral("color: %1;").arg(ui_theme::crit())
                 : QString());

    QString summary = fleetSummaryText(shown, now);
    if (!m_fleetFilterValue.isEmpty()) {
        summary = QStringLiteral("filter %1 - %2")
                      .arg(m_fleetFilterValue, summary);
    }
    m_fleetSummary->setText(summary);

    QString note = fleetNoteText(shown);
    if (hidden > 0) {
        note += QStringLiteral("; the filter hides %1 peer(s)").arg(hidden);
    }
    int unlabelled = 0;
    for (const FleetPeer &peer : m_fleet.peers) {
        if (!peer.isSelf && peer.labels.isEmpty()) {
            ++unlabelled;
        }
    }
    if (unlabelled > 0 && !facets.isEmpty()) {
        note += QStringLiteral("; %1 peer(s) carry no labels").arg(unlabelled);
    }
    const QString groupNote = fleetGroupsNote(shown.peers, m_fleetGroupKey);
    if (!groupNote.isEmpty()) {
        note += QStringLiteral("; ") + groupNote;
    }
    if (!m_fleet.unusedLabels.isEmpty()) {
        note += QStringLiteral("; labels for %1 name no peer")
                    .arg(m_fleet.unusedLabels.join(QStringLiteral(", ")));
    }
    m_fleetNote->setText(note);
    m_fleetShare->setText(fleetShareText(m_fleet));

    // A selected row that the filter hides falls back to this machine, so the
    // detail card never describes a machine that is not on screen.
    if (!m_fleetFilterValue.isEmpty() && m_fleetSelected >= 0
        && m_fleetSelected < m_fleet.peers.size()) {
        const FleetPeer &selectedPeer = m_fleet.peers.at(m_fleetSelected);
        bool visible = selectedPeer.isSelf;
        for (const QPair<QString, QString> &label : selectedPeer.labels) {
            if (QStringLiteral("%1=%2").arg(label.first, label.second)
                == m_fleetFilterValue) {
                visible = true;
            }
        }
        if (!visible) {
            m_fleetSelected = 0;
        }
    }

    // --- M163: grouping. The key list comes from the peers the filter shows,
    // so a group-by never offers a key the visible rows do not carry.
    const QStringList groupKeys = fleetLabelKeys(shown.peers);
    if (m_fleetGroup != nullptr) {
        const QString groupSignature = groupKeys.join(QLatin1Char('|'));
        if (groupSignature != m_fleetGroupSignature) {
            if (!m_fleetGroupKey.isEmpty() && !groupKeys.contains(m_fleetGroupKey)) {
                m_fleetGroupKey.clear();
            }
            m_fleetGroupSignature = groupSignature;
            const QSignalBlocker blocker(m_fleetGroup);
            m_fleetGroup->clear();
            m_fleetGroup->addItem(QStringLiteral("none"), QString());
            for (const QString &key : groupKeys) {
                m_fleetGroup->addItem(key, key);
            }
            m_fleetGroup->setCurrentIndex(
                qMax(0, m_fleetGroup->findData(m_fleetGroupKey)));
            m_fleetGroup->setEnabled(!groupKeys.isEmpty());
        }
    }
    const QList<FleetGroup> groups = fleetGroups(shown.peers, m_fleetGroupKey);
    QList<int> order;
    if (m_fleetGroupKey.isEmpty()) {
        for (int i = 0; i < m_fleet.peers.size(); ++i) {
            order.append(i);
        }
    } else {
        // This machine first (it is the reference point, not a peer), then the
        // groups in their own order, each followed by its members in the
        // fleet's order.
        for (int i = 0; i < m_fleet.peers.size(); ++i) {
            if (m_fleet.peers.at(i).isSelf) {
                order.append(i);
            }
        }
        for (const FleetGroup &group : groups) {
            for (int i = 0; i < m_fleet.peers.size(); ++i) {
                const FleetPeer &peer = m_fleet.peers.at(i);
                if (peer.isSelf) {
                    continue;
                }
                QString value = fleetLabelValue(peer, group.key);
                if (value.isEmpty()) {
                    value = QStringLiteral("(no %1)").arg(group.key);
                }
                if (value == group.value) {
                    order.append(i);
                }
            }
        }
    }

    const int selected = qBound(0, m_fleetSelected,
                                qMax(0, m_fleet.peers.size() - 1));
    m_fleetTable->blockSignals(true);
    m_fleetTable->clear();
    QString currentGroup;
    for (const int i : order) {
        const FleetPeer &peer = m_fleet.peers.at(i);
        bool visible = true;
        if (!m_fleetFilterValue.isEmpty() && !peer.isSelf) {
            visible = false;
            for (const QPair<QString, QString> &label : peer.labels) {
                if (QStringLiteral("%1=%2").arg(label.first, label.second)
                    == m_fleetFilterValue) {
                    visible = true;
                }
            }
        }
        if (!visible) {
            continue;
        }
        if (!m_fleetGroupKey.isEmpty() && !peer.isSelf) {
            QString value = fleetLabelValue(peer, m_fleetGroupKey);
            if (value.isEmpty()) {
                value = QStringLiteral("(no %1)").arg(m_fleetGroupKey);
            }
            if (value != currentGroup) {
                currentGroup = value;
                for (const FleetGroup &group : groups) {
                    if (group.value != value) {
                        continue;
                    }
                    auto *header = new QTreeWidgetItem(m_fleetTable);
                    header->setText(0, fleetGroupRowText(group));
                    header->setForeground(0, QColor(ui_theme::accent()));
                    QFont headerFont = m_fleetTable->font();
                    headerFont.setBold(true);
                    header->setFont(0, headerFont);
                    header->setFlags(Qt::NoItemFlags);
                    m_fleetTable->setFirstColumnSpanned(
                        m_fleetTable->topLevelItemCount() - 1, QModelIndex(),
                        true);
                    break;
                }
            }
        }
        auto *item = new QTreeWidgetItem(m_fleetTable);
        item->setData(0, Qt::UserRole, i);
        QString name = peer.name.isEmpty() ? peer.address : peer.name;
        if (peer.isSelf) {
            name = QStringLiteral("* %1").arg(name);
        }
        item->setText(0, name);
        item->setText(1, peer.online && peer.cpuPercent >= 0.0
                             ? QString::number(peer.cpuPercent, 'f', 0)
                             : QStringLiteral("--"));
        // A peer that is not answering has no memory reading this tick, so the
        // cell reads "--" instead of a percentage of a stale last guess.
        double memPct = -1.0;
        if (peer.online && peer.memTotalKb > 0) {
            memPct = 100.0 * double(peer.memAvailableKb)
                / double(peer.memTotalKb);
        }
        item->setText(2, memPct < 0.0
                             ? QStringLiteral("--")
                             : QStringLiteral("%1%").arg(memPct, 0, 'f', 0));
        item->setText(3, peer.online && peer.load1 >= 0.0
                             ? QString::number(peer.load1, 'f', 2)
                             : QStringLiteral("--"));
        item->setText(4, peer.everSeen ? fleetPeerAgeText(peer, now)
                                       : QStringLiteral("--"));
        item->setText(5, fleetPeerStateText(peer, now, m_fleet.pollMs));
        if (!peer.labelsNote.isEmpty()) {
            // A refused label line is loud: the peer keeps polling, the row
            // says the labels are wrong, and the detail says what to fix.
            item->setText(6, QStringLiteral("refused"));
            item->setForeground(6, QColor(ui_theme::warn()));
            item->setToolTip(6, fleetLabelsRefusalText(peer));
        } else {
            item->setText(6, peer.labels.isEmpty()
                                 ? QStringLiteral("--")
                                 : fleetLabelsText(peer.labels));
            if (!peer.labels.isEmpty()) {
                item->setForeground(6, QColor(ui_theme::muted()));
                // The column elides in a narrow window; the whole set is one
                // hover away, and the detail card prints it too.
                item->setToolTip(6, fleetLabelsText(peer.labels));
            }
        }
        for (int column = 1; column < 6; ++column) {
            item->setTextAlignment(column, Qt::AlignRight | Qt::AlignVCenter);
        }

        QColor nameColor(ui_theme::text());
        if (peer.isSelf) {
            nameColor = QColor(ui_theme::accent());
        } else if (!peer.configured) {
            nameColor = QColor(ui_theme::warn());
        }
        item->setForeground(0, nameColor);
        QColor stateColor(ui_theme::ok());
        if (peer.isSelf) {
            stateColor = QColor(ui_theme::muted());
        } else if (!peer.configured || peer.refused) {
            stateColor = QColor(ui_theme::warn());
        } else if (!peer.online) {
            stateColor = QColor(ui_theme::crit());
        } else if (fleetPeerStale(peer, now, m_fleet.pollMs)) {
            stateColor = QColor(ui_theme::warn());
        }
        item->setForeground(5, stateColor);
        if (i == selected) {
            m_fleetTable->setCurrentItem(item);
        }
    }
    if (m_fleetTable->topLevelItemCount() == 0) {
        auto *item = new QTreeWidgetItem(m_fleetTable);
        item->setText(0, QStringLiteral("no peer carries %1")
                             .arg(m_fleetFilterValue));
        item->setForeground(0, QColor(ui_theme::dim()));
        m_fleetTable->setFirstColumnSpanned(0, QModelIndex(), true);
    }
    m_fleetTable->blockSignals(false);
    fitTableHeight(m_fleetTable, 12);

    if (m_chartFleet != nullptr && worst >= 0.0) {
        m_chartFleet->push(worst);
    }
    updateFleetDetail();
}

void DashboardPanel::updateFleetDetail() {
    if (m_fleetDetail == nullptr) {
        return;
    }
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const int index = qBound(0, m_fleetSelected,
                             qMax(0, m_fleet.peers.size() - 1));
    if (m_fleet.peers.isEmpty()) {
        m_fleetDetail->setText(fleetSummaryText(m_fleet, now));
        return;
    }
    m_fleetDetail->setText(
        fleetPeerDetailText(m_fleet.peers.at(index), now, m_fleet.pollMs));
}

void DashboardPanel::updateCloudPanel(const DisplaySnapshot &snapshot) {
    const CloudSnapshot &cloud = snapshot.cloud;
    // Scope: a real instance describes itself ("this boot"); a host that only
    // has a CLI identity describes the account. For the account the tile leads
    // with a RUNNING instance (the "current" one); with nothing running it
    // falls back to the most recently launched row - the last one that ran -
    // and names the state, so the age is never presented as if it were live.
    const bool hostScope = !cloud.identity.instanceId.isEmpty();
    const CloudFleetInstance *shown = nullptr;
    if (!hostScope && !cloud.fleet.rows.isEmpty()) {
        const CloudFleetInstance *newestRunning = nullptr;
        const CloudFleetInstance *newestAny = nullptr;
        for (const CloudFleetInstance &row : cloud.fleet.rows) {
            const bool newer = newestAny == nullptr ||
                               row.launchedAtMs > newestAny->launchedAtMs;
            if (newer) {
                newestAny = &row;
            }
            if (row.state == QLatin1String("running") &&
                (newestRunning == nullptr ||
                 row.launchedAtMs > newestRunning->launchedAtMs)) {
                newestRunning = &row;
            }
        }
        // Running first (the "current" instance), else the most recently
        // launched row: the last one that ran. The selection only drives the
        // detail pane; the summary tile must not follow a click.
        shown = newestRunning != nullptr ? newestRunning : newestAny;
    }

    const qint64 ageSec = hostScope ? cloud.instanceAgeSec
                                    : (shown != nullptr ? shown->ageSec : -1);
    double monthly = hostScope ? cloud.projectedMonthlyUsd
                               : (shown != nullptr ? shown->monthlyUsd : -1.0);
    double accrued = cloud.accruedUsd;
    if (!hostScope) {
        accrued = -1.0;
        if (shown != nullptr && shown->ratePerHour >= 0.0 &&
            shown->ageSec >= 0) {
            accrued =
                computeCloudCost(shown->ratePerHour, shown->ageSec).accruedUsd;
        }
    }

    m_cloudTileProvider->setText(
        cloud.available ? cloudProviderLabel(cloud.identity.provider)
                        : QStringLiteral("--"));
    m_cloudTileAccrued->setText(
        accrued >= 0.0 ? formatCostMoney(accrued) : QStringLiteral("--"));
    m_cloudTileMonthly->setText(
        monthly >= 0.0 ? formatCostMoney(monthly) : QStringLiteral("--"));
    m_cloudTileAge->setText(
        ageSec >= 0 ? cloudUptimeText(ageSec) : QStringLiteral("--"));
    if (m_cloudTileAccruedCaption != nullptr) {
        m_cloudTileAccruedCaption->setText(
            hostScope ? QStringLiteral("ACCRUED (BOOT)")
                      : QStringLiteral("COST (LAUNCH)"));
    }
    if (m_cloudTileAgeNote != nullptr) {
        // Which instance the three numbers describe, and its state: a stopped
        // or terminated row must never read like a live one.
        m_cloudTileAgeNote->setText(
            hostScope
                ? QStringLiteral("this host")
                : (shown != nullptr
                       ? QStringLiteral("%1 · %2").arg(shown->name, shown->state)
                       : QStringLiteral("no instances")));
    }

    m_cloudSummary->setText(cloudSummaryText(cloud));
    if (m_cloudFootprint != nullptr) {
        m_cloudFootprint->setText(cloudFootprintText(cloud.footprint));
    }
    if (m_cloudSpendSummary != nullptr) {
        const CloudSpendStatus &spend = cloud.spend;
        m_cloudSpendSummary->setText(cloudSpendSummaryText(spend));
        // M88: the burn line rides the spend detail - it is the same data
        // expressed as a rate, and it is pointless when nothing was billed.
        m_cloudSpendDetail->setText(
            spend.available
                ? cloudSpendDetailText(spend) + QStringLiteral("\n")
                      + cloudBurnText(snapshot.cloud.burn)
                : cloudSpendDetailText(spend));
        m_cloudSpendServices->clear();
        for (const CloudSpendService &service : spend.services) {
            auto *item =
                new QTreeWidgetItem(m_cloudSpendServices,
                                    {service.name,
                                     service.usd < 0.0
                                         ? QString()
                                         : cloudSpendAmountText(service.usd)});
            if (spend.monthToDateUsd > 0.0 && service.usd >= 0.0) {
                item->setText(1,
                              QStringLiteral("%1  %2%")
                                  .arg(cloudSpendAmountText(service.usd),
                                       QString::number(
                                           service.usd / spend.monthToDateUsd
                                               * 100.0,
                                           'f', 1)));
            }
        }
        // M167: the per-tag split, its shares, and why it might be absent.
        if (m_cloudTeams != nullptr) {
            m_cloudTeams->clear();
            for (const CloudSpendGroup &group : spend.groups) {
                auto *item = new QTreeWidgetItem(m_cloudTeams);
                item->setText(0, group.name);
                QString amount = group.usd < 0.0
                                     ? QStringLiteral("--")
                                     : cloudSpendAmountText(group.usd);
                if (group.share >= 0.0) {
                    amount += QStringLiteral("  %1%").arg(
                        QString::number(group.share, 'f', 1));
                }
                item->setText(1, amount);
                item->setText(2, group.account.isEmpty()
                                     ? QStringLiteral("--")
                                     : group.account);
                item->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
            }
            if (m_cloudTeamsNote != nullptr) {
                QString note = cloudSpendGroupsNote(spend.costGroup);
                if (!spend.groupsError.isEmpty()) {
                    note = QStringLiteral("spend by tag %1: %2 (the bill above "
                                          "is unaffected)")
                               .arg(spend.costGroup, spend.groupsError);
                } else if (!spend.costGroup.isEmpty()
                           && spend.groups.isEmpty()) {
                    note = QStringLiteral("spend by tag %1: no grouped rows in "
                                          "this window yet (Cost Explorer lags "
                                          "up to 24 h)")
                               .arg(spend.costGroup);
                }
                m_cloudTeamsNote->setText(note);
            }
            if (m_cloudTeams->topLevelItemCount() == 0) {
                auto *placeholder = new QTreeWidgetItem(m_cloudTeams);
                placeholder->setText(
                    0, spend.costGroup.isEmpty()
                           ? QStringLiteral("spend by tag is off")
                           : QStringLiteral("no grouped rows yet"));
                placeholder->setForeground(0, QColor(ui_theme::dim()));
                m_cloudTeams->setFirstColumnSpanned(0, QModelIndex(), true);
            }
            fitTableHeight(m_cloudTeams, 10);
        }
        if (m_cloudSpendServices->topLevelItemCount() == 0) {
            auto *placeholder = new QTreeWidgetItem(m_cloudSpendServices);
            placeholder->setText(
                0, spend.available
                       ? QStringLiteral("no services billed in this window")
                       : QStringLiteral("waiting for the cost query"));
            placeholder->setForeground(0, QColor(ui_theme::dim()));
            m_cloudSpendServices->setFirstColumnSpanned(
                0, QModelIndex(), true);
        }
        fitTableHeight(m_cloudSpendServices, 10);
        if (spend.days.size() > 1) {
            QList<double> values;
            values.reserve(spend.days.size());
            for (const CloudSpendDay &day : spend.days) {
                values.append(day.usd);
            }
            m_chartCloudSpend->setValues(values);
        }
    }
    m_cloudDetail->setText(cloudDetailText(cloud));
    m_cloudCost->setText(cloudCostText(cloud));
    m_cloudApp->setText(cloudAppText(cloud));

    const CloudFleetStatus &fleet = cloud.fleet;
    // Off a cloud instance there is no provider to list, so the card states
    // the gate instead of "0 instances", which would read as an empty account.
    const QString fleetText =
        cloud.available ? fleetSummaryText(fleet) : fleetNoProviderText();
    m_cloudFleetSummary->setText(fleetText);
    if (m_cloudPreflight != nullptr) {
        // The button must never be a surprise: this line is exactly what the
        // next listing runs, and what it will not run (Cost Explorer is
        // billable, so it is stated as excluded).
        CloudFleetOptions planOptions;
        planOptions.enabled = cloud.footprint.inventory;
        planOptions.timeoutMs = cloud.footprint.inventoryTimeoutMs;
        planOptions.identityAuto = cloud.footprint.identityAuto;
        planOptions.regionConcurrency = cloud.footprint.regionConcurrency;
        m_cloudPreflight->setText(
            cloudFleetPlanText(cloud.identity, planOptions));
    }
    if (m_cloudIac != nullptr) {
        // The sampler sets the note on every tick, so what is shown is exactly
        // what the last state read produced (gate, parse error, or the diff).
        m_cloudIac->setText(cloud.iac.note.isEmpty()
                                ? iacGateText(cloud.iac.path)
                                : cloud.iac.note);
    }
    if (m_cloudIacSection != nullptr) {
        // Off by default: no terraform configured, no section.
        m_cloudIacSection->setVisible(!cloud.iac.path.isEmpty());
    }
    if (m_cloudFleet != nullptr) {
        m_cloudFleet->setUpdatesEnabled(false);
        m_cloudFleet->clear();
        m_cloudFleetRows = fleet.rows;
        for (const CloudFleetInstance &row : fleet.rows) {
            auto *item = new QTreeWidgetItem(m_cloudFleet);
            item->setText(0, row.isSelf
                                 ? QStringLiteral("* %1").arg(row.name)
                                 : row.name);
            // M165: which account the row came from, right after the name -
            // the same instance id means nothing without it, and a last column
            // is the first one a narrow window clips.
            const QString account = row.accountLabel.isEmpty()
                                        ? row.account
                                        : row.accountLabel;
            item->setText(1, account.isEmpty() ? QStringLiteral("--") : account);
            if (!row.account.isEmpty()) {
                item->setToolTip(
                    1, row.accountLabel.isEmpty()
                           ? row.account
                           : QStringLiteral("%1 - account %2")
                                 .arg(row.accountLabel, row.account));
            }
            item->setText(
                2, row.instanceType.isEmpty() ? QStringLiteral("--")
                                              : row.instanceType);
            item->setText(
                3, row.region.isEmpty() ? QStringLiteral("--") : row.region);
            QString state = row.state;
            if (row.spot && state == QLatin1String("running")) {
                state = QStringLiteral("running (spot)");
            }
            item->setText(4, state);
            item->setText(
                5, row.ageSec >= 0 ? cloudUptimeText(row.ageSec)
                                   : QStringLiteral("--"));
            item->setText(
                6, row.monthlyUsd >= 0.0 ? formatCostMoney(row.monthlyUsd)
                                         : QStringLiteral("--"));
            item->setTextAlignment(5, Qt::AlignRight | Qt::AlignVCenter);
            item->setTextAlignment(6, Qt::AlignRight | Qt::AlignVCenter);
            if (row.isSelf) {
                item->setForeground(0, QColor(ui_theme::accent()));
            }
            QColor stateColor(ui_theme::text());
            if (row.state == QLatin1String("running")) {
                stateColor = QColor(ui_theme::ok());
            } else if (row.state == QLatin1String("pending")) {
                stateColor = QColor(ui_theme::warn());
            } else if (row.state == QLatin1String("terminated")) {
                stateColor = QColor(ui_theme::crit());
            } else if (row.state == QLatin1String("stopped") ||
                       row.state == QLatin1String("suspended")) {
                stateColor = QColor(ui_theme::dim());
            }
            item->setForeground(4, stateColor);
        }
        if (fleet.rows.isEmpty()) {
            auto *item = new QTreeWidgetItem(m_cloudFleet);
            item->setText(0, fleetText);
            item->setForeground(0, QColor(ui_theme::dim()));
            m_cloudFleet->setFirstColumnSpanned(0, QModelIndex(), true);
            m_cloudFleetSelectedId.clear();
            if (m_cloudFleetDetail != nullptr) {
                m_cloudFleetDetail->setText(QStringLiteral(
                    "-- no instance selected (the account listing is empty)"));
            }
            if (m_cloudFleetDetailB != nullptr) {
                m_cloudFleetDetailB->clear();
            }
        } else {
            // Keep the row the reader chose; otherwise lead with this machine
            // when it is in the listing, else the first row, so the detail
            // pane is never blank while there is something to describe.
            int select = fleet.selfIndex >= 0 ? fleet.selfIndex : 0;
            for (int i = 0; i < fleet.rows.size(); ++i) {
                if (!m_cloudFleetSelectedId.isEmpty() &&
                    fleet.rows.at(i).instanceId == m_cloudFleetSelectedId) {
                    select = i;
                    break;
                }
            }
            if (select >= 0 && select < m_cloudFleet->topLevelItemCount()) {
                m_cloudFleet->setCurrentItem(
                    m_cloudFleet->topLevelItem(select));
            }
        }
        m_cloudFleet->setUpdatesEnabled(true);
        fitTableHeight(m_cloudFleet, 10);
    }

    // M166: desired vs actual, and the tag audit.
    if (m_cloudAsg != nullptr) {
        m_cloudAsg->setUpdatesEnabled(false);
        m_cloudAsg->clear();
        int short_groups = 0;
        for (const CloudAsg &asg : fleet.asgs) {
            auto *item = new QTreeWidgetItem(m_cloudAsg);
            item->setText(0, asg.name);
            item->setText(1, asg.region.isEmpty() ? QStringLiteral("--")
                                                  : asg.region);
            item->setText(2, QString::number(asg.desired));
            item->setText(3, QString::number(asg.instances));
            item->setText(4, QString::number(asg.running));
            for (int column = 2; column < 5; ++column) {
                item->setTextAlignment(column,
                                       Qt::AlignRight | Qt::AlignVCenter);
            }
            if (asg.desired > 0 && asg.instances < asg.desired) {
                ++short_groups;
                item->setForeground(3, QColor(ui_theme::crit()));
            } else if (asg.instances > 0 && asg.running < asg.instances) {
                item->setForeground(4, QColor(ui_theme::warn()));
            }
        }
        if (fleet.asgs.isEmpty() && m_cloudAsg->topLevelItemCount() == 0) {
            auto *placeholder = new QTreeWidgetItem(m_cloudAsg);
            placeholder->setText(0, fleet.asgError.isEmpty()
                                        ? QStringLiteral("no Auto Scaling "
                                                         "groups in this "
                                                         "account")
                                        : QStringLiteral("the orchestrator "
                                                         "query was refused"));
            placeholder->setForeground(0, QColor(ui_theme::dim()));
            m_cloudAsg->setFirstColumnSpanned(0, QModelIndex(), true);
        }
        m_cloudAsg->setUpdatesEnabled(true);
        fitTableHeight(m_cloudAsg, 6);
        if (m_cloudAsgNote != nullptr) {
            if (fleet.asgs.isEmpty() && !fleet.asgError.isEmpty()) {
                m_cloudAsgNote->setText(
                    QStringLiteral("capacity: %1 - the listing itself worked; "
                                   "grant autoscaling:DescribeAutoScalingGroups "
                                   "to include it")
                        .arg(fleet.asgError));
            } else if (fleet.asgs.isEmpty()) {
                m_cloudAsgNote->setText(
                    fleet.attempted && fleet.available
                        ? QStringLiteral("no Auto Scaling groups in this account")
                        : QStringLiteral("capacity: waiting for the listing"));
            } else if (short_groups == 0) {
                m_cloudAsgNote->setText(
                    QStringLiteral("%1 group(s), every one at its desired "
                                   "capacity").arg(fleet.asgs.size()));
            } else {
                m_cloudAsgNote->setText(
                    QStringLiteral("%1 group(s) - %2 short of desired capacity "
                                   "(a launch or AZ problem, not an app one)")
                        .arg(fleet.asgs.size())
                        .arg(short_groups));
            }
        }
    }
    if (m_cloudTags != nullptr) {
        QString text = cloudTagAuditText(fleet.tagAudit);
        // The offenders by name, bounded: a page that lists 300 untagged
        // instances is a page nobody reads.
        QStringList names;
        for (int index : fleet.tagAudit.offenders) {
            if (index < 0 || index >= fleet.rows.size()
                || names.size() >= 8) {
                break;
            }
            const CloudFleetInstance &row = fleet.rows.at(index);
            names << (row.accountLabel.isEmpty()
                          ? row.name
                          : QStringLiteral("%1 (%2)").arg(row.name,
                                                          row.accountLabel));
        }
        if (!names.isEmpty()) {
            text += QStringLiteral(" - %1").arg(names.join(QStringLiteral(", ")));
            const int rest = fleet.tagAudit.offenders.size() - names.size();
            if (rest > 0) {
                text += QStringLiteral(", +%1 more").arg(rest);
            }
        }
        m_cloudTags->setText(text);
    }
    if (m_chartCloudFleet != nullptr && fleet.available) {
        m_chartCloudFleet->push(fleet.running);
    }

    if (m_cloudConsumers != nullptr) {
        m_cloudConsumers->clear();
        for (const CloudConsumer &consumer : cloud.consumers) {
            auto *item = new QTreeWidgetItem(m_cloudConsumers);
            item->setText(0, consumer.name);
            item->setText(1, QString::number(consumer.pid));
            item->setText(2, QStringLiteral("%1%").arg(consumer.cpuPercent, 0, 'f', 1));
            item->setText(3, formatCostMoney(consumer.usdPerHour));
            for (int column = 1; column < 4; ++column) {
                item->setTextAlignment(column, Qt::AlignRight | Qt::AlignVCenter);
            }
        }
        if (cloud.consumers.isEmpty()) {
            auto *item = new QTreeWidgetItem(m_cloudConsumers);
            item->setText(0, cloud.available
                                 ? QStringLiteral("no priced processes in the "
                                                  "focused app")
                                 : QStringLiteral("cloud: unavailable"));
            item->setForeground(0, QColor(ui_theme::dim()));
        }
    }

    if (m_chartCloudApp != nullptr && cloud.appCostPerHour >= 0.0) {
        m_chartCloudApp->push(cloud.appCostPerHour);
    }
}

void DashboardPanel::updateSensorsPanel(const DisplaySnapshot &snapshot) {
    const SensorsSnapshot &sensors = snapshot.sensors;
    m_sensorTree->clear();

    const auto tint = [](QLabel *label, int severity) {
        const QColor color = severity >= 2 ? QColor(ui_theme::crit())
                            : severity == 1 ? QColor(ui_theme::warn())
                                            : QColor(ui_theme::text());
        label->setStyleSheet(QStringLiteral("color: %1;").arg(color.name()));
    };

    if (!m_osSensors && !m_osBattery) {
        const QString gate = unsupportedOsText(QStringLiteral("sensors"));
        m_sensorSummary->setText(gate);
        m_sensorTileHot->setText(QStringLiteral("--"));
        m_sensorTileFans->setText(QStringLiteral("--"));
        m_sensorTilePower->setText(QStringLiteral("--"));
        m_sensorTileBattery->setText(QStringLiteral("--"));
        m_batterySummary->setText(gate);
        m_batteryDetail->setText(QStringLiteral("--"));
        m_adapters->setText(QStringLiteral("--"));
        return;
    }

    if (!sensors.available) {
        const QString note = sensors.note.isEmpty()
                                 ? QStringLiteral("sensors: no readings")
                                 : sensors.note;
        m_sensorSummary->setText(note);
        m_sensorTileHot->setText(QStringLiteral("--"));
        m_sensorTileFans->setText(QStringLiteral("--"));
        m_sensorTilePower->setText(QStringLiteral("--"));
        m_sensorTileBattery->setText(QStringLiteral("--"));
        m_batterySummary->setText(note);
        m_batteryDetail->setText(QStringLiteral("--"));
        m_adapters->setText(adaptersText(sensors));
        return;
    }

    m_sensorSummary->setText(sensorsSummaryText(sensors));

    if (sensors.hottestCelsius >= 0.0) {
        m_sensorTileHot->setText(
            QStringLiteral("%1 \u00b0C").arg(sensors.hottestCelsius, 0, 'f', 1));
    } else {
        m_sensorTileHot->setText(QStringLiteral("--"));
    }
    tint(m_sensorTileHot, sensors.hottestSeverity);

    m_sensorTileFans->setText(
        sensors.maxFanRpm < 0.0
            ? QStringLiteral("--")
            : QStringLiteral("%1 rpm").arg(sensors.maxFanRpm, 0, 'f', 0));
    tint(m_sensorTileFans, 0);

    m_sensorTilePower->setText(
        sensors.totalPowerW < 0.0
            ? QStringLiteral("--")
            : QStringLiteral("%1 W").arg(sensors.totalPowerW, 0, 'f', 1));
    tint(m_sensorTilePower, 0);

    if (sensors.batteries.isEmpty()) {
        m_sensorTileBattery->setText(QStringLiteral("--"));
        m_batterySummary->setText(
            m_osBattery
                ? QStringLiteral("battery: no battery reported (desktop or VM)")
                : unsupportedOsText(QStringLiteral("battery")));
        m_batteryDetail->setText(QStringLiteral("--"));
    } else {
        const BatteryReading &first = sensors.batteries.constFirst();
        m_sensorTileBattery->setText(
            first.capacityPercent >= 0
                ? QStringLiteral("%1%").arg(first.capacityPercent)
                : batteryStateText(first.state));
        tint(m_sensorTileBattery,
             first.capacityPercent >= 0 && first.capacityPercent <= 10 ? 2
             : first.capacityPercent >= 0 && first.capacityPercent <= 20 ? 1
                                                                        : 0);
        QStringList summary;
        for (const BatteryReading &battery : sensors.batteries) {
            summary.append(batterySummaryText(battery));
        }
        m_batterySummary->setText(summary.join(QLatin1String("\n")));
        m_batteryDetail->setText(
            batteryDetailText(sensors.batteries.constFirst()));
    }
    m_adapters->setText(adaptersText(sensors));

    for (const SensorChip &chip : sensors.chips) {
        for (const SensorReading &reading : chip.readings) {
            if (reading.kind != SensorKind::Temperature
                && reading.kind != SensorKind::Fan
                && reading.kind != SensorKind::Power) {
                continue;
            }
            auto *item = new QTreeWidgetItem();
            item->setText(0, chip.name);
            item->setText(1, reading.label);
            item->setText(2, sensorValueText(reading));
            if (reading.hasCrit) {
                item->setText(3, QStringLiteral("crit %1 %2")
                                    .arg(reading.crit, 0, 'f', 1)
                                    .arg(sensorUnit(reading.kind)));
            } else if (reading.hasWarn) {
                item->setText(3, QStringLiteral("high %1 %2")
                                    .arg(reading.warn, 0, 'f', 1)
                                    .arg(sensorUnit(reading.kind)));
            }
            item->setTextAlignment(2, Qt::AlignRight | Qt::AlignVCenter);
            item->setTextAlignment(3, Qt::AlignRight | Qt::AlignVCenter);
            const int severity = sensorSeverity(reading);
            if (severity >= 2) {
                item->setForeground(0, QColor(ui_theme::crit()));
            } else if (severity == 1) {
                item->setForeground(0, QColor(ui_theme::warn()));
            }
            m_sensorTree->addTopLevelItem(item);
        }
    }

    if (m_chartSensorTemp != nullptr && sensors.hottestCelsius >= 0.0) {
        m_chartSensorTemp->push(sensors.hottestCelsius);
    }
    if (m_chartSensorPower != nullptr && sensors.totalPowerW >= 0.0) {
        m_chartSensorPower->push(sensors.totalPowerW);
    }
}

void DashboardPanel::updateSloPanel(const SloReport &report) {
    const bool live = report.available && report.total > 0;
    if (!live) {
        m_sloSli->setText(QStringLiteral("--"));
        m_sloObj->setText(QStringLiteral("--"));
        m_sloBudget->setText(QStringLiteral("--"));
        m_sloBurn->setText(QStringLiteral("--"));
        m_sloBurn->setStyleSheet(QStringLiteral("color: %1;")
                                     .arg(ui_theme::text()));
        m_sloSummary->setStyleSheet(
            QStringLiteral("color: %1;").arg(ui_theme::dim()));
        m_sloSummary->setText(QStringLiteral("collecting availability samples"));
        m_slo->setStyleSheet(QStringLiteral("color: %1;")
                                 .arg(ui_theme::dim()));
        m_slo->setText(QStringLiteral("no burn windows yet"));
        return;
    }
    const QString sliPct = QString::number(report.sli * 100.0, 'f', 3);
    const QString objPct = QString::number(report.objective * 100.0, 'f', 3);
    const double budgetPct = qBound<double>(
        0.0, report.budgetRemaining * 100.0, 100.0);
    const QString budPct = QString::number(budgetPct, 'f', 1);
    m_sloSli->setText(sliPct + QStringLiteral("%"));
    m_sloObj->setText(objPct + QStringLiteral("%"));
    m_sloBudget->setText(budPct + QStringLiteral("%"));
    m_sloBudget->setStyleSheet(
        budgetPct <= 0.0
            ? QStringLiteral("color: %1;").arg(ui_theme::crit())
            : QStringLiteral("color: %1;").arg(ui_theme::text()));

    double burn = 0.0;
    for (const SloWindow &window : report.windows) {
        burn = qMax(burn, window.burnRate);
    }
    const QString burnText = burn >= 10.0
        ? QString::number(burn, 'f', 0)
        : QString::number(burn, 'f', 2);
    m_sloBurn->setText(burnText + QStringLiteral("x"));
    m_sloBurn->setStyleSheet(QStringLiteral("color: %1;").arg(
        burn >= 1.0 ? ui_theme::crit()
                    : (burn >= 0.25 ? ui_theme::warn()
                                    : ui_theme::ok())));

    // Attainment card (Nobl9 model vocabulary: objective / SLI / budget;
    // chip state = budget breached or within).
    m_sloSummary->setStyleSheet(QStringLiteral(""));
    m_sloSummary->setText(
        QStringLiteral(
            "%1<br/><span style=\"color:%2;\">%3</span>&nbsp;&nbsp;%4 good "
            "/ %5 bad of %6 samples")
            .arg(report.name.toHtmlEscaped(),
                 report.breached ? ui_theme::crit() : ui_theme::ok(),
                 report.breached ? QStringLiteral("BUDGET EXHAUSTED")
                                 : QStringLiteral("target met"))
            .arg(report.good)
            .arg(report.bad)
            .arg(report.total));

    // Burn-rate rows: one per rolling window, colored by consumption speed.
    QString burnRows;
    for (const SloWindow &window : report.windows) {
        const QString rateColor = window.burnRate >= 1.0
            ? ui_theme::crit()
            : (window.burnRate >= 0.25 ? ui_theme::warn()
                                       : ui_theme::ok());
        burnRows += QStringLiteral(
            "%1&nbsp;&nbsp;&nbsp;<span style=\"color:%2;\">%3x</span>")
                        .arg(window.label,
                             rateColor,
                             QString::number(window.burnRate, 'f', 2))
                    + QStringLiteral("<br/>");
    }
    m_slo->setStyleSheet(QStringLiteral(""));
    m_slo->setText(burnRows.trimmed());

    if (m_chartSlo != nullptr) {
        m_chartSlo->push(qBound<double>(0.0, report.sli * 100.0, 100.0));
        m_chartSlo->pushB(qBound<double>(0.0,
                                         report.budgetRemaining * 100.0,
                                         100.0));
    }
}

void DashboardPanel::setIncidents(const QList<Incident> &incidents) {
    // Tile counts off the grouped tracker snapshot.
    int open = 0;
    int crit = 0;
    int warn = 0;
    int resolved = 0;
    for (const Incident &incident : incidents) {
        if (incident.status != QStringLiteral("open")) {
            ++resolved;
            continue;
        }
        ++open;
        if (incident.severity.compare(QLatin1String("critical"),
                                      Qt::CaseInsensitive) == 0
            || incident.severity.compare(QLatin1String("high"),
                                         Qt::CaseInsensitive) == 0) {
            ++crit;
        } else {
            ++warn;
        }
    }
    m_incOpen->setText(QString::number(open));
    m_incCrit->setText(QString::number(crit));
    m_incWarn->setText(QString::number(warn));
    m_incResolved->setText(QString::number(resolved));
    m_incCrit->setStyleSheet(
        crit > 0 ? QStringLiteral("color: %1;").arg(ui_theme::crit())
                 : QStringLiteral("color: %1;").arg(ui_theme::text()));
    m_incWarn->setStyleSheet(
        warn > 0 ? QStringLiteral("color: %1;").arg(ui_theme::warn())
                 : QStringLiteral("color: %1;").arg(ui_theme::text()));

    if (m_chartIncOpen != nullptr) {
        m_chartIncOpen->push(static_cast<double>(open));
    }

    // Grouped active list (Alertmanager-style fold-by-key rows).
    if (open == 0) {
        m_incidentsSummary->setStyleSheet(
            QStringLiteral("color: %1;").arg(ui_theme::dim()));
        m_incidentsSummary->setText(QStringLiteral("no open incidents"));
        m_incidents->setText(incidentsDetailText(incidents));
        return;
    }
    m_incidentsSummary->setStyleSheet(QStringLiteral(""));
    QString text;
    int rows = 0;
    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    for (const Incident &incident : incidents) {
        if (incident.status != QStringLiteral("open") || rows++ >= 14) {
            continue;
        }
        const QString sev = incident.severity.toUpper();
        const qint64 ageMs = incident.openedAt > 0
            ? qMax<qint64>(0, nowMs - incident.openedAt)
            : -1;
        const QString age = ageMs < 0
            ? QString()
            : (ageMs >= 3600000
                ? QStringLiteral("%1h").arg(ageMs / 3600000)
                : QStringLiteral("%1m").arg(ageMs / 60000));
        text += QStringLiteral(
            "<span style=\"color:%1;\">[%6]</span>"
            "&nbsp;&nbsp;<span style=\"color:%2;\">[%3]</span>"
            "&nbsp;%4&nbsp;&nbsp;x%5")
            .arg(incident.flapping ? ui_theme::warn() : ui_theme::accent(),
                 ui_theme::statusColor(sev),
                 sev,
                 incident.title)
            .arg(incident.count)
            .arg(incident.flapping ? QStringLiteral("FLAPPING")
                                   : QStringLiteral("OPEN"))
            + (incident.owner.isEmpty()
                   ? QStringLiteral("&nbsp;&nbsp;<span style=\"color:%1;\">"
                                    "unowned</span>")
                         .arg(ui_theme::dim())
                   : QStringLiteral("&nbsp;&nbsp;<span style=\"color:%1;\">"
                                    "@%2</span>")
                         .arg(ui_theme::dim(), incident.owner))
            + (incident.rules.size() > 1
                   ? QStringLiteral("&nbsp;&nbsp;<span style=\"color:%1;\">"
                                    "group %2</span>")
                         .arg(ui_theme::dim(), incident.groupKey)
                   : QString())
            + (age.isEmpty()
                   ? QString()
                   : QStringLiteral("&nbsp;&middot;&nbsp;&nbsp;%1").arg(age))
            + QStringLiteral("<br/>");
    }
    m_incidentsSummary->setText(text.trimmed());
    // Bounded history (grouped rows incl. resolved snapshots) keeps the
    // Alertmanager-grid formatting from M35.
    m_incidents->setText(incidentsDetailText(incidents));
}

void DashboardPanel::setSyntheticSnapshot(const SyntheticSnapshot &snapshot) {
    m_integrationInputs.synthetic = snapshot.available;
    m_integrationInputs.checks = snapshot.results.size();
    m_integrationInputs.checksDown = snapshot.downCount;
    updateIntegrations();
    m_syntheticSummary->setText(syntheticSummaryText(snapshot));
    m_synthetic->setText(syntheticDetailText(snapshot));

    // Synthetic-page tiles + latency history (M61t); the agent ships
    // no synthetic metric (SaaS-scheduled tests), so the rate series
    // name is Crowsnest-own.
    if (snapshot.available && !snapshot.results.isEmpty()) {
        double totalMs = 0.0;
        int measured = 0;
        for (const ProbeResult &probe : snapshot.results) {
            if (probe.success && probe.totalMs > 0.0) {
                totalMs += probe.totalMs;
                ++measured;
            }
        }
        m_synTileChecks->setText(QString::number(snapshot.results.size()));
        m_synTileUp->setText(QString::number(snapshot.upCount));
        m_synTileDown->setText(QString::number(snapshot.downCount));
        m_synTileDown->setStyleSheet(
            snapshot.downCount > 0
                ? QStringLiteral("color: %1;").arg(ui_theme::crit())
                : QStringLiteral("color: %1;").arg(ui_theme::text()));
        m_synTileAvg->setText(
            measured > 0
                ? QStringLiteral("%1").arg(totalMs / measured, 0, 'f', 0)
                : QStringLiteral("--"));
        if (m_chartSynthetic != nullptr && measured > 0) {
            m_chartSynthetic->push(totalMs / measured);
        }
    } else {
        m_synTileChecks->setText(QStringLiteral("--"));
        m_synTileUp->setText(QStringLiteral("--"));
        m_synTileDown->setText(QStringLiteral("--"));
        m_synTileAvg->setText(QStringLiteral("--"));
    }
}

void DashboardPanel::setTraceSnapshot(const TraceSnapshot &snapshot) {
    m_integrationInputs.traces = snapshot.available;
    m_integrationInputs.spans = snapshot.spanCount;
    updateIntegrations();
    m_traceSummary->setText(traceSummaryText(snapshot));
    m_traceMap->setText(traceServiceMapText(snapshot));
    m_traceServices->setText(traceServicesText(snapshot));

    // Traces-page tiles (M61v): span flow + mean service latency.
    if (snapshot.available) {
        m_traceTileTraces->setText(QString::number(snapshot.traceCount));
        m_traceTileSpans->setText(QString::number(snapshot.spanCount));
        m_traceTileErrors->setText(QString::number(snapshot.errorCount));
        m_traceTileErrors->setStyleSheet(
            snapshot.errorCount > 0
                ? QStringLiteral("color: %1;").arg(ui_theme::crit())
                : QStringLiteral("color: %1;").arg(ui_theme::text()));
        m_traceTileServices->setText(
            QString::number(snapshot.services.size()));
        double sum = 0.0;
        for (const ServiceLatency &svc : snapshot.services) {
            sum += svc.avgMs;
        }
        if (m_chartTrace != nullptr && !snapshot.services.isEmpty()) {
            m_chartTrace->push(sum / snapshot.services.size());
        }
    } else {
        m_traceTileTraces->setText(QStringLiteral("--"));
        m_traceTileSpans->setText(QStringLiteral("--"));
        m_traceTileErrors->setText(QStringLiteral("--"));
        m_traceTileServices->setText(QStringLiteral("--"));
    }
    m_traceRecent->setText(traceRecentText(snapshot));
}

void DashboardPanel::setPathSnapshot(const PathSnapshot &snapshot) {
    // Path-page tiles (M61m): honest "--" until mtr reports arrive.
    if (!snapshot.available || snapshot.reports.isEmpty()) {
        m_pathTileTargets->setText(QStringLiteral("--"));
        m_pathTileHops->setText(QStringLiteral("--"));
        m_pathTileLoss->setText(QString());
        m_pathTileLoss->setStyleSheet(QStringLiteral("color: %1;")
                                          .arg(ui_theme::text()));
        m_pathTileLoss->setText(QStringLiteral("--"));
        m_pathTileRtt->setText(QStringLiteral("--"));
    } else {
        int hopCount = 0;
        double worstLoss = 0.0;
        for (const PathReport &report : snapshot.reports) {
            hopCount = qMax(hopCount, report.hops.size());
            worstLoss = qMax(worstLoss, report.worstLoss());
        }
        const double rtt = snapshot.reports.first().avgRttMs();
        m_pathTileTargets->setText(
            QString::number(snapshot.reports.size()));
        m_pathTileHops->setText(QString::number(hopCount));
        m_pathTileLoss->setText(
            QStringLiteral("%1%").arg(worstLoss, 0, 'f', 1));
        m_pathTileLoss->setStyleSheet(
            QStringLiteral("color: %1;").arg(
                worstLoss >= 1.0 ? ui_theme::crit()
                                 : ui_theme::text()));
        m_pathTileRtt->setText(
            QStringLiteral("%1ms").arg(rtt, 0, 'f', 1));
        if (m_chartPath != nullptr) {
            m_chartPath->push(qMax(0.0, rtt));
        }
    }

    m_pathSummary->setText(pathSummaryText(snapshot));
    m_pathTargets->setText(pathTargetsText(snapshot));
    m_pathHops->clear();
    if (snapshot.reports.isEmpty()) {
        return;
    }
    for (const PathHop &hop : snapshot.reports.first().hops) {
        auto *item = new QTreeWidgetItem();
        item->setText(0, QString::number(hop.index));
        item->setText(1, hop.host);
        item->setText(2, QString::number(hop.lossPercent, 'f', 1));
        item->setText(3, QString::number(hop.sent));
        item->setText(4, QString::number(hop.lastMs, 'f', 1));
        item->setText(5, QString::number(hop.avgMs, 'f', 1));
        item->setText(6, QString::number(hop.bestMs, 'f', 1));
        item->setText(7, QString::number(hop.worstMs, 'f', 1));
        item->setText(8, QString::number(hop.stdevMs, 'f', 1));
        for (int col = 0; col < 9; ++col) {
            item->setTextAlignment(col, Qt::AlignRight | Qt::AlignVCenter);
        }
        if (hop.lossPercent > 0.0) {
            item->setForeground(1, QColor(QStringLiteral("#d1685f")));
        }
        m_pathHops->addTopLevelItem(item);
    }
}

void DashboardPanel::setStatsdSnapshot(const StatsdSnapshot &snapshot) {
    m_integrationInputs.statsd = snapshot.available;
    m_integrationInputs.series = snapshot.series.size();
    updateIntegrations();
    m_statsdSummary->setText(statsdSummaryText(snapshot));
    m_statsd->setText(snapshot.available ? statsdDetailText(snapshot)
                                         : QStringLiteral("--"));

    m_statMetrics->setText(QString::number(snapshot.metrics));
    m_statEvents->setText(QString::number(snapshot.events));
    m_statSvc->setText(QString::number(snapshot.serviceChecks));
    m_statErrors->setText(QString::number(snapshot.parseErrors));
    m_statErrors->setStyleSheet(
        snapshot.parseErrors > 0
            ? QStringLiteral("color: %1;").arg(ui_theme::crit())
            : QStringLiteral("color: %1;").arg(ui_theme::text()));

    // Per-tick ingest rates from cumulative counters (reset-aware).
    const quint64 dMetrics =
        snapshot.metrics >= m_lastStatMetrics
            ? snapshot.metrics - m_lastStatMetrics
            : snapshot.metrics;
    const quint64 dEvents =
        snapshot.events >= m_lastStatEvents
            ? snapshot.events - m_lastStatEvents
            : snapshot.events;
    const quint64 dSvc =
        snapshot.serviceChecks >= m_lastStatSvc
            ? snapshot.serviceChecks - m_lastStatSvc
            : snapshot.serviceChecks;
    const quint64 dErr =
        snapshot.parseErrors >= m_lastStatErr
            ? snapshot.parseErrors - m_lastStatErr
            : snapshot.parseErrors;
    const bool counts =
        snapshot.datagrams > 0 && !m_firstStatsdTick;
    m_lastStatMetrics = snapshot.metrics;
    m_lastStatEvents = snapshot.events;
    m_lastStatSvc = snapshot.serviceChecks;
    m_lastStatErr = snapshot.parseErrors;
    m_firstStatsdTick = false;

    if (counts) {
        m_statMetricsStore.push(static_cast<double>(dMetrics));
        m_statEventsStore.push(static_cast<double>(dEvents));
        m_statSvcStore.push(static_cast<double>(dSvc));
        m_statErrStore.push(static_cast<double>(dErr));
        if (m_chartStatRate != nullptr) {
            m_chartStatRate->push(static_cast<double>(dMetrics));
        }
        if (m_chartStatEvents != nullptr) {
            m_chartStatEvents->push(static_cast<double>(dEvents));
            m_chartStatEvents->pushB(static_cast<double>(dSvc));
        }
        if (m_chartStatErrors != nullptr) {
            m_chartStatErrors->push(static_cast<double>(dErr));
        }
    }
    setDeltaLabel(m_deltaMetrics, m_statMetricsStore, 2.0, true);
    setDeltaLabel(m_deltaEvents, m_statEventsStore, 2.0, true);
    setDeltaLabel(m_deltaSvc, m_statSvcStore, 2.0, true);
    setDeltaLabel(m_deltaErr, m_statErrStore, 2.0, true);

    // Series explorer: top rows by name (snapshot already sorted).
    if (m_statsdSeriesTree != nullptr) {
        m_statsdSeriesTree->clear();
        int shown = 0;
        for (const StatsdSeries &series : snapshot.series) {
            if (shown++ >= 80) {
                auto *more = new QTreeWidgetItem(m_statsdSeriesTree);
                more->setText(0, QStringLiteral("... %1 more")
                                     .arg(snapshot.series.size() - 80));
                more->setForeground(0, QColor(ui_theme::muted()));
                break;
            }
            auto *item = new QTreeWidgetItem(m_statsdSeriesTree);
            item->setText(0, series.name);
            item->setText(1, series.type);
            item->setText(2, series.tags);
            QString value;
            if (series.type == QStringLiteral("counter")) {
                value = QStringLiteral("sum %1")
                            .arg(QString::number(series.sum, 'f', 2));
            } else if (series.type == QStringLiteral("set")) {
                value = QStringLiteral("unique %1").arg(series.unique);
            } else if (series.type == QStringLiteral("gauge")) {
                value = QStringLiteral("last %1")
                            .arg(QString::number(series.last, 'f', 2));
            } else {
                value = QStringLiteral("avg %1")
                            .arg(QString::number(series.avg, 'f', 2));
            }
            item->setText(3, value);
            item->setText(4, QString::number(series.count));
        }
    }
    m_lastStatsd = snapshot;
}

void DashboardPanel::setDbmSnapshot(const DbmSnapshot &snapshot) {
    m_integrationInputs.dbm = snapshot.available;
    m_integrationInputs.dbName = snapshot.database;
    updateIntegrations();
    m_dbmSummary->setText(dbmSummaryText(snapshot));
    m_dbm->setText(dbmDetailText(snapshot));
    m_dbmStatements->setText(dbmStatementsText(snapshot));

    // Databases-page tiles (M61x): the shipped postgres integration's
    // vocabulary (postgresql.buffer_hit/commits/rollbacks/deadlocks).
    if (snapshot.available) {
        m_dbTileCache->setText(
            QStringLiteral("%1%").arg(snapshot.cacheHitPercent, 0, 'f', 1));
        m_dbTileCommits->setText(
            QStringLiteral("%1").arg(snapshot.commitsPerSec, 0, 'f', 1));
        m_dbTileRollbacks->setText(
            QString::number(snapshot.xactRollback));
        m_dbTileRollbacks->setStyleSheet(
            snapshot.xactRollback > 0
                ? QStringLiteral("color: %1;").arg(ui_theme::warn())
                : QStringLiteral("color: %1;").arg(ui_theme::text()));
        m_dbTileDeadlocks->setText(
            QString::number(snapshot.deadlocks));
        m_dbTileDeadlocks->setStyleSheet(
            snapshot.deadlocks > 0
                ? QStringLiteral("color: %1;").arg(ui_theme::crit())
                : QStringLiteral("color: %1;").arg(ui_theme::text()));
        if (m_chartDb != nullptr) {
            m_chartDb->push(snapshot.commitsPerSec);
            m_chartDb->pushB(static_cast<double>(snapshot.xactRollback));
        }
    } else {
        m_dbTileCache->setText(QStringLiteral("--"));
        m_dbTileCommits->setText(QStringLiteral("--"));
        m_dbTileRollbacks->setText(QStringLiteral("--"));
        m_dbTileDeadlocks->setText(QStringLiteral("--"));
    }
}

void DashboardPanel::setTlsSnapshot(const TlsSnapshot &snapshot) {
    m_integrationInputs.tls = snapshot.available;
    m_integrationInputs.tlsTargets = snapshot.results.size();
    updateIntegrations();
    m_tlsSummary->setText(tlsSummaryText(snapshot));
    m_tls->setText(tlsDetailText(snapshot));
}

void DashboardPanel::setFimSnapshot(const FimSnapshot &snapshot) {
    m_fimSummary->setText(m_osFim ? fimSummaryText(snapshot)
                                  : unsupportedOsText(QStringLiteral("fim")));
    m_fim->setText(m_osFim ? fimDetailText(snapshot)
                           : unsupportedOsText(QStringLiteral("fim")));
    // Security-page FILE CHANGES tile (M61w): drift count or n/a on
    // gated OSes.
    if (m_osFim && snapshot.available && !snapshot.baseline) {
        m_secTileFim->setText(QString::number(snapshot.changes.size()));
    } else {
        m_secTileFim->setText(m_osFim ? QStringLiteral("--")
                                      : QStringLiteral("n/a"));
    }
}

QPushButton *DashboardPanel::makeActionButton(const QString &text,
                                              const QString &id,
                                              QWidget *parent) {
    auto *button = new QPushButton(text, parent);
    button->setObjectName(QStringLiteral("ddActionBtn"));
    button->setFont(monoFont(10));
    button->setCursor(Qt::PointingHandCursor);
    button->setProperty("ddActionId", id);
    m_processActionButtons.append(button);
    connect(button, &QPushButton::clicked, this,
            [this, id]() { triggerProcessAction(id); });
    return button;
}

int DashboardPanel::selectedProcessPid() const {
    if (m_procs == nullptr) {
        return 0;
    }
    const QList<QTreeWidgetItem *> selected = m_procs->selectedItems();
    if (selected.isEmpty()) {
        return 0;
    }
    return selected.first()->data(0, Qt::UserRole).toInt();
}

QString DashboardPanel::selectedProcessName() const {
    if (m_procs == nullptr) {
        return QString();
    }
    const QList<QTreeWidgetItem *> selected = m_procs->selectedItems();
    if (selected.isEmpty()) {
        return QString();
    }
    return selected.first()->text(0);
}

void DashboardPanel::triggerProcessAction(const QString &id) {
    const int pid = selectedProcessPid();
    if (pid <= 0) {
        setActionStatus(QStringLiteral("select a process row first"), false);
        return;
    }

    ProcessAction action;
    action.pid = pid;
    action.name = selectedProcessName();

    if (id == QStringLiteral("term")) {
        action.kind = ProcessActionKind::Signal;
        action.signal = ProcessSignal::Term;
    } else if (id == QStringLiteral("kill")) {
        action.kind = ProcessActionKind::Signal;
        action.signal = ProcessSignal::Kill;
    } else if (id == QStringLiteral("hup")) {
        action.kind = ProcessActionKind::Signal;
        action.signal = ProcessSignal::Hup;
    } else if (id == QStringLiteral("pause")) {
        action.kind = ProcessActionKind::Signal;
        action.signal = ProcessSignal::Stop;
    } else if (id == QStringLiteral("resume")) {
        action.kind = ProcessActionKind::Signal;
        action.signal = ProcessSignal::Cont;
    } else if (id == QStringLiteral("nice-up")) {
        action.kind = ProcessActionKind::Renice;
        action.niceValue = 5;
        action.relative = true;
    } else if (id == QStringLiteral("nice-down")) {
        action.kind = ProcessActionKind::Renice;
        action.niceValue = -5;
        action.relative = true;
    } else if (id == QStringLiteral("io-idle")) {
        action.kind = ProcessActionKind::Ionice;
        action.ioClass = IoPriorityClass::Idle;
        action.ioLevel = 0;
    } else if (id == QStringLiteral("io-be")) {
        action.kind = ProcessActionKind::Ionice;
        action.ioClass = IoPriorityClass::BestEffort;
        action.ioLevel = 4;
    } else if (id == QStringLiteral("oom-up")) {
        action.kind = ProcessActionKind::OomScore;
        action.oomScoreAdj = 500;
        action.relative = true;
    } else if (id == QStringLiteral("oom-down")) {
        action.kind = ProcessActionKind::OomScore;
        action.oomScoreAdj = -500;
        action.relative = true;
    } else {
        return;
    }

    // Destructive signals ask for a second press on the same row instead of
    // a modal: the HUD stays usable and the status line states the target.
    if (processActionNeedsConfirm(action)) {
        if (m_confirmPid != pid || m_confirmSignal != action.signal) {
            m_confirmPid = pid;
            m_confirmSignal = action.signal;
            if (m_actionStatus != nullptr) {
                m_actionStatus->setStyleSheet(
                    QStringLiteral("color: %1;").arg(ui_theme::warn()));
                m_actionStatus->setText(
                    QStringLiteral("confirm: %1 - press the same button again")
                        .arg(processActionConfirmText(action)));
            }
            return;
        }
    }

    m_confirmPid = 0;
    emit processActionRequested(action);
}

void DashboardPanel::setActionStatus(const QString &text, bool ok) {
    if (m_actionStatus == nullptr) {
        return;
    }
    m_actionStatus->setStyleSheet(
        QStringLiteral("color: %1;").arg(ok ? ui_theme::ok() : ui_theme::crit()));
    m_actionStatus->setText(text);
}

void DashboardPanel::setServiceStatus(const QString &text, bool ok) {
    if (m_serviceStatus == nullptr) {
        return;
    }
    m_serviceStatus->setStyleSheet(
        QStringLiteral("color: %1;").arg(ok ? ui_theme::ok() : ui_theme::crit()));
    m_serviceStatus->setText(text);
}

void DashboardPanel::setContainerStatus(const QString &text, bool ok) {
    if (m_containerStatus == nullptr) {
        return;
    }
    m_containerStatus->setStyleSheet(
        QStringLiteral("color: %1;").arg(ok ? ui_theme::ok() : ui_theme::crit()));
    m_containerStatus->setText(text);
}
void DashboardPanel::fillDockerTable() {
    if (m_dockerTable == nullptr) {
        return;
    }
    m_dockerTable->clear();
    for (const DockerContainer &container : m_lastDocker.containers) {
        auto *item = new QTreeWidgetItem(m_dockerTable);
        item->setData(0, Qt::UserRole, container.id);
        item->setText(0, container.name.isEmpty() ? container.id
                                                  : container.name);
        item->setText(1, container.image);
        item->setText(2, container.state);
        item->setText(3, container.status);
        if (container.hasDepth) {
            const DockerDepth &depth = container.depth;
            if (depth.cpuPercent >= 0.0) {
                item->setText(4,
                              QStringLiteral("%1 %").arg(depth.cpuPercent, 0,
                                                         'f', 1));
            }
            if (depth.hasMem) {
                const QString limit =
                    depth.memLimitBytes > 0
                        ? formatBytesCompact(depth.memLimitBytes)
                        : QStringLiteral("unlimited");
                item->setText(5, QStringLiteral("%1 / %2")
                                     .arg(formatBytesCompact(depth.memUsedBytes),
                                          limit));
            }
            if (depth.hasNet) {
                item->setText(6, QStringLiteral("%1 / %2")
                                     .arg(formatBytesCompact(depth.netRxBytes),
                                          formatBytesCompact(depth.netTxBytes)));
            }
            if (depth.pids >= 0) {
                item->setText(7, QString::number(depth.pids));
            }
        }
        // M88: how long this container has been below the idle limits.
        const qint64 idleSeconds =
            m_idleSeconds.value(container.id.isEmpty() ? container.name
                                                       : container.id,
                                -1);
        if (idleSeconds >= 0) {
            item->setText(8, idleSeconds >= 3600
                                 ? QStringLiteral("%1h").arg(idleSeconds / 3600)
                                 : QStringLiteral("%1m")
                                       .arg(idleSeconds / 60));
            item->setForeground(8, QBrush(QColor(ui_theme::warn())));
        }
        const bool bad = container.crashed
            || container.health == QLatin1String("unhealthy")
            || (container.state != QLatin1String("running")
                && container.state != QLatin1String("healthy"));
        item->setForeground(2, QBrush(QColor(
            bad ? ui_theme::crit() : ui_theme::ok())));
    }

}

void DashboardPanel::setIdleContainers(const QList<IdleContainer> &idle,
                                       const IdleLimits &limits) {
    m_idleSeconds.clear();
    for (const IdleContainer &row : idle) {
        m_idleSeconds.insert(row.id.isEmpty() ? row.name : row.id,
                             row.idleSeconds);
    }
    if (m_docker != nullptr && !m_lastDocker.containers.isEmpty()) {
        fillDockerTable();
    }
    m_idleSummary = idleContainerSummaryText(idle, limits);
    if (m_docker != nullptr) {
        QString text = m_dockerBaseText;
        if (text.isEmpty()) {
            text = m_idleSummary;
        } else {
            text += QStringLiteral("\n") + m_idleSummary;
        }
        m_docker->setText(text);
    }
}

