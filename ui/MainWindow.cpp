#include "MainWindow.h"

#include <QColor>
#include <QComboBox>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStatusBar>
#include <QStringList>
#include <QTableWidget>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

#include "app/DemoLayout.h"

namespace {

constexpr int kNormalIntervalMs = 200;

// Every status carries a text symbol as well as a colour, so it never relies on colour alone (NFR3).
QString statusText(const cooling::ZoneSnapshot& zone) {
    QString text;
    if (zone.state == "Normal") {
        text = QStringLiteral("● Normal");
    } else if (zone.state == "Warning") {
        text = QStringLiteral("▲ WARNING");
    } else if (zone.state == "Critical") {
        text = QStringLiteral("■ CRITICAL");
    } else if (zone.state == "Throttled") {
        text = QStringLiteral("▼ THROTTLED");
    } else {
        text = QStringLiteral("◆ Recovering");
    }
    if (zone.sensorDegraded) {
        text += QStringLiteral(" (sensor lost)");
    }
    return text;
}

QColor statusColour(const std::string& state) {
    if (state == "Warning") return QColor(255, 236, 179);
    if (state == "Critical") return QColor(255, 179, 179);
    if (state == "Throttled") return QColor(255, 204, 153);
    if (state == "Recovering") return QColor(204, 229, 255);
    return QColor(220, 245, 220);
}

QTableWidget* makeTable(const QStringList& headers, bool editable = false) {
    auto* table = new QTableWidget(0, headers.size());
    table->setHorizontalHeaderLabels(headers);
    if (!editable) {
        table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    }
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->verticalHeader()->setVisible(false);
    table->horizontalHeader()->setStretchLastSection(true);
    return table;
}

void fillCombo(QComboBox* combo, const std::vector<std::string>& names) {
    combo->clear();
    for (const std::string& name : names) {
        combo->addItem(QString::fromStdString(name));
    }
}

// ---- the layout editor's text cells: "ai_training 0.9, standard 0.7" and "liquid 30, air 20" ----

QString formatRacks(const std::vector<cooling::RackSpecDto>& racks) {
    QStringList parts;
    for (const cooling::RackSpecDto& rack : racks) {
        parts << QStringLiteral("%1 %2").arg(QString::fromStdString(rack.workloadType)).arg(rack.utilization);
    }
    return parts.join(QStringLiteral(", "));
}

QString formatUnits(const std::vector<cooling::UnitSpecDto>& units) {
    QStringList parts;
    for (const cooling::UnitSpecDto& unit : units) {
        parts << QStringLiteral("%1 %2").arg(QString::fromStdString(unit.unitType)).arg(unit.capacityKw);
    }
    return parts.join(QStringLiteral(", "));
}

// Splits "type number, type number" into pairs. Returns false and sets `error` if a part is malformed.
bool parsePairs(const QString& text, std::vector<std::pair<std::string, double>>& pairs, QString& error) {
    pairs.clear();
    const QStringList entries = text.split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (const QString& entry : entries) {
        const QStringList words = entry.simplified().split(QLatin1Char(' '), Qt::SkipEmptyParts);
        bool numberOk = false;
        const double number = words.size() == 2 ? words[1].toDouble(&numberOk) : 0.0;
        if (words.size() != 2 || !numberOk) {
            error = QObject::tr("\"%1\" should look like: type number").arg(entry.trimmed());
            return false;
        }
        pairs.emplace_back(words[0].toStdString(), number);
    }
    return true;
}

}  // namespace

MainWindow::MainWindow(cooling::SimulationController& controller, cooling::IncidentQueryService& incidents,
                       StoreFactory storeFactory, QWidget* parent)
    : QMainWindow(parent),
      controller_(controller),
      incidents_(incidents),
      storeFactory_(std::move(storeFactory)),
      timer_(new QTimer(this)),
      clockLabel_(new QLabel),
      startPauseButton_(new QPushButton(tr("Start"))),
      speedCombo_(new QComboBox),
      throttlingCombo_(new QComboBox),
      failoverCombo_(new QComboBox),
      zoneTable_(makeTable({tr("Zone"), tr("Status"), tr("Temp (°C)"), tr("Heat (kW)"),
                            tr("Cooling (kW)"), tr("Units up"), tr("Throttled racks")})),
      zoneFilter_(new QComboBox),
      incidentTable_(makeTable({tr("Time (s)"), tr("Type"), tr("Zone"), tr("Details")})),
      failedTable_(makeTable({tr("Zone"), tr("Failed unit"), tr("Maintenance record")})),
      technicianEdit_(new QLineEdit),
      layoutTable_(makeTable({tr("Zone"), tr("Racks (workload utilization, …)"),
                              tr("Cooling units (type kW, …)")},
                             true)) {
    setWindowTitle(tr("Data Centre Cooling Simulator"));
    resize(1100, 720);

    auto* tabs = new QTabWidget;
    tabs->addTab(buildDashboardTab(), tr("Dashboard"));
    tabs->addTab(buildHistoryTab(), tr("Incident History"));
    tabs->addTab(buildMaintenanceTab(), tr("Maintenance"));
    tabs->addTab(buildLayoutTab(), tr("Layout"));
    setCentralWidget(tabs);

    connect(timer_, &QTimer::timeout, this, &MainWindow::onTimerTick);
    refreshPolicies();
    reloadZoneFilter();
    loadLayoutIntoEditor(controller_.currentLayout());
    refresh();
}

// ---- building the four views --------------------------------------------------------------------

QWidget* MainWindow::buildDashboardTab() {
    auto* stepButton = new QPushButton(tr("Step"));
    auto* failButton = new QPushButton(tr("Simulate Failure…"));
    auto* saveButton = new QPushButton(tr("Save…"));
    auto* loadButton = new QPushButton(tr("Load…"));

    speedCombo_->addItem(tr("Normal speed"), kNormalIntervalMs);
    speedCombo_->addItem(tr("Slow (watch each state)"), 800);
    speedCombo_->addItem(tr("Fast"), 50);

    auto* controls = new QHBoxLayout;
    controls->addWidget(startPauseButton_);
    controls->addWidget(stepButton);
    controls->addWidget(failButton);
    controls->addWidget(speedCombo_);
    controls->addStretch();
    controls->addWidget(clockLabel_);

    auto* policies = new QHBoxLayout;
    policies->addWidget(new QLabel(tr("Throttling policy:")));
    policies->addWidget(throttlingCombo_);
    policies->addWidget(new QLabel(tr("Failover strategy:")));
    policies->addWidget(failoverCombo_);
    policies->addStretch();
    policies->addWidget(saveButton);
    policies->addWidget(loadButton);

    auto* layout = new QVBoxLayout;
    layout->addLayout(controls);
    layout->addLayout(policies);
    layout->addWidget(zoneTable_, 1);

    auto* page = new QWidget;
    page->setLayout(layout);

    connect(startPauseButton_, &QPushButton::clicked, this, &MainWindow::onStartPause);
    connect(stepButton, &QPushButton::clicked, this, &MainWindow::onStepOnce);
    connect(failButton, &QPushButton::clicked, this, &MainWindow::onSimulateFailure);
    connect(speedCombo_, &QComboBox::currentIndexChanged, this, &MainWindow::onSpeedChanged);
    connect(throttlingCombo_, &QComboBox::currentIndexChanged, this, &MainWindow::onThrottlingChosen);
    connect(failoverCombo_, &QComboBox::currentIndexChanged, this, &MainWindow::onFailoverChosen);
    connect(saveButton, &QPushButton::clicked, this, &MainWindow::onSave);
    connect(loadButton, &QPushButton::clicked, this, &MainWindow::onLoad);
    return page;
}

QWidget* MainWindow::buildHistoryTab() {
    auto* header = new QHBoxLayout;
    header->addWidget(new QLabel(tr("Everything that happened, newest first.")));
    header->addStretch();
    header->addWidget(new QLabel(tr("Zone:")));
    header->addWidget(zoneFilter_);

    auto* layout = new QVBoxLayout;
    layout->addLayout(header);
    layout->addWidget(incidentTable_, 1);

    auto* page = new QWidget;
    page->setLayout(layout);

    connect(zoneFilter_, &QComboBox::currentIndexChanged, this, [this](int) { refreshIncidents(); });
    return page;
}

QWidget* MainWindow::buildMaintenanceTab() {
    technicianEdit_->setPlaceholderText(tr("Technician name"));
    auto* logButton = new QPushButton(tr("Log maintenance record"));
    auto* resolveButton = new QPushButton(tr("Resolve incident"));

    auto* actions = new QHBoxLayout;
    actions->addWidget(new QLabel(tr("Technician:")));
    actions->addWidget(technicianEdit_, 1);
    actions->addWidget(logButton);
    actions->addWidget(resolveButton);

    auto* layout = new QVBoxLayout;
    layout->addWidget(new QLabel(tr("A failed cooling unit returns to service only after a technician "
                                    "logs a maintenance record for it. Select a failed unit below.")));
    layout->addWidget(failedTable_, 1);
    layout->addLayout(actions);

    auto* page = new QWidget;
    page->setLayout(layout);

    connect(logButton, &QPushButton::clicked, this, &MainWindow::onLogMaintenance);
    connect(resolveButton, &QPushButton::clicked, this, &MainWindow::onResolveIncident);
    return page;
}

QWidget* MainWindow::buildLayoutTab() {
    auto* addButton = new QPushButton(tr("Add zone"));
    auto* removeButton = new QPushButton(tr("Remove selected zone"));
    auto* applyButton = new QPushButton(tr("Apply layout"));
    auto* resetButton = new QPushButton(tr("Reset to demo layout"));

    QStringList workloads;
    for (const std::string& name : controller_.workloadTypeNames()) {
        workloads << QString::fromStdString(name);
    }
    QStringList units;
    for (const std::string& name : controller_.coolingUnitTypeNames()) {
        units << QString::fromStdString(name);
    }
    auto* help = new QLabel(tr("Edit a cell by double-clicking it. Workload types: %1. Cooling unit types: %2. "
                               "Utilization is 0 to 1. Applying a layout restarts the simulation at time 0.")
                                .arg(workloads.join(QStringLiteral(", ")), units.join(QStringLiteral(", "))));
    help->setWordWrap(true);

    auto* buttons = new QHBoxLayout;
    buttons->addWidget(addButton);
    buttons->addWidget(removeButton);
    buttons->addStretch();
    buttons->addWidget(resetButton);
    buttons->addWidget(applyButton);

    auto* layout = new QVBoxLayout;
    layout->addWidget(help);
    layout->addWidget(layoutTable_, 1);
    layout->addLayout(buttons);

    auto* page = new QWidget;
    page->setLayout(layout);

    connect(addButton, &QPushButton::clicked, this, &MainWindow::onAddZoneRow);
    connect(removeButton, &QPushButton::clicked, this, &MainWindow::onRemoveZoneRow);
    connect(applyButton, &QPushButton::clicked, this, &MainWindow::onApplyLayout);
    connect(resetButton, &QPushButton::clicked, this, &MainWindow::onResetLayout);
    return page;
}

// ---- dashboard actions -----------------------------------------------------------------------------

void MainWindow::onTimerTick() {
    controller_.step();
    refresh();
}

void MainWindow::onStartPause() {
    if (timer_->isActive()) {
        timer_->stop();
        startPauseButton_->setText(tr("Start"));
    } else {
        timer_->start(speedCombo_->currentData().toInt());
        startPauseButton_->setText(tr("Pause"));
    }
}

void MainWindow::onStepOnce() {
    controller_.step();
    refresh();
}

void MainWindow::onSpeedChanged(int index) {
    if (timer_->isActive() && index >= 0) {
        timer_->start(speedCombo_->itemData(index).toInt());
    }
}

void MainWindow::onSimulateFailure() {
    const int row = zoneTable_->currentRow();
    if (row < 0) {
        QMessageBox::information(this, tr("Simulate Failure"), tr("Select a zone in the table first."));
        return;
    }
    const std::string zoneId = zoneTable_->item(row, 0)->text().toStdString();

    QStringList unitChoices;
    for (const std::string& id : controller_.activeUnitIds(zoneId)) {
        unitChoices << QString::fromStdString(id);
    }
    if (unitChoices.isEmpty()) {
        QMessageBox::information(this, tr("Simulate Failure"), tr("This zone has no active cooling units left."));
        return;
    }

    bool chosen = false;
    const QString unit = QInputDialog::getItem(this, tr("Simulate Failure"), tr("Cooling unit to fail:"),
                                               unitChoices, 0, false, &chosen);
    if (!chosen) {
        return;
    }

    const auto answer = QMessageBox::question(
        this, tr("Confirm failure"),
        tr("Fail cooling unit %1 in %2?").arg(unit, QString::fromStdString(zoneId)));
    if (answer != QMessageBox::Yes) {
        return;  // cancelled: no state change
    }

    controller_.triggerFailure(zoneId, unit.toStdString());
    refresh();
}

void MainWindow::onThrottlingChosen(int index) {
    if (index >= 0) {
        showResult(controller_.selectThrottlingPolicy(throttlingCombo_->itemText(index).toStdString()));
    }
}

void MainWindow::onFailoverChosen(int index) {
    if (index >= 0) {
        showResult(controller_.selectFailoverStrategy(failoverCombo_->itemText(index).toStdString()));
    }
}

void MainWindow::onSave() {
    const QString path = QFileDialog::getSaveFileName(this, tr("Save simulation state"),
                                                      QStringLiteral("cooling-state.txt"),
                                                      tr("Cooling state (*.txt);;All files (*)"));
    if (path.isEmpty()) {
        return;
    }
    const auto store = storeFactory_(path.toStdString());
    showResult(controller_.saveState(*store));
}

void MainWindow::onLoad() {
    const QString path = QFileDialog::getOpenFileName(this, tr("Load simulation state"), QString(),
                                                      tr("Cooling state (*.txt);;All files (*)"));
    if (path.isEmpty()) {
        return;
    }
    const auto store = storeFactory_(path.toStdString());
    const cooling::OperationResult result = controller_.loadState(*store);
    showResult(result);
    if (result.ok) {
        refreshPolicies();
        reloadZoneFilter();
        loadLayoutIntoEditor(controller_.currentLayout());
        refresh();
    }
}

// ---- maintenance (FR9) -----------------------------------------------------------------------------

void MainWindow::onLogMaintenance() {
    const int row = failedTable_->currentRow();
    if (row < 0) {
        QMessageBox::information(this, tr("Maintenance"), tr("Select a failed unit first."));
        return;
    }
    showResult(controller_.logMaintenance(failedTable_->item(row, 0)->text().toStdString(),
                                          failedTable_->item(row, 1)->text().toStdString(),
                                          technicianEdit_->text().trimmed().toStdString()));
    refresh();
}

void MainWindow::onResolveIncident() {
    const int row = failedTable_->currentRow();
    if (row < 0) {
        QMessageBox::information(this, tr("Maintenance"), tr("Select a failed unit first."));
        return;
    }
    showResult(controller_.resolveIncident(failedTable_->item(row, 0)->text().toStdString(),
                                           failedTable_->item(row, 1)->text().toStdString()));
    refresh();
}

// ---- layout configuration (FR7) ----------------------------------------------------------------

void MainWindow::onAddZoneRow() {
    const int row = layoutTable_->rowCount();
    layoutTable_->insertRow(row);
    layoutTable_->setItem(row, 0, new QTableWidgetItem(tr("Zone-%1").arg(row + 1)));
    layoutTable_->setItem(row, 1, new QTableWidgetItem(QStringLiteral("standard 0.5")));
    layoutTable_->setItem(row, 2, new QTableWidgetItem(QStringLiteral("air 20")));
}

void MainWindow::onRemoveZoneRow() {
    const int row = layoutTable_->currentRow();
    if (row >= 0) {
        layoutTable_->removeRow(row);
    }
}

void MainWindow::onApplyLayout() {
    std::vector<cooling::ZoneSpecDto> layout;
    for (int row = 0; row < layoutTable_->rowCount(); ++row) {
        const auto text = [this, row](int column) {
            const QTableWidgetItem* item = layoutTable_->item(row, column);
            return item != nullptr ? item->text() : QString();
        };

        cooling::ZoneSpecDto zone{text(0).trimmed().toStdString(), {}, {}};
        std::vector<std::pair<std::string, double>> pairs;
        QString error;

        if (!parsePairs(text(1), pairs, error)) {
            QMessageBox::warning(this, tr("Layout"), tr("Row %1, racks: %2").arg(row + 1).arg(error));
            return;
        }
        for (const auto& pair : pairs) {
            zone.racks.push_back({pair.first, pair.second});
        }
        if (!parsePairs(text(2), pairs, error)) {
            QMessageBox::warning(this, tr("Layout"), tr("Row %1, cooling units: %2").arg(row + 1).arg(error));
            return;
        }
        for (const auto& pair : pairs) {
            zone.units.push_back({pair.first, pair.second});
        }
        layout.push_back(std::move(zone));
    }

    const cooling::OperationResult result = controller_.applyLayout(layout);
    showResult(result);
    if (result.ok) {
        timer_->stop();
        startPauseButton_->setText(tr("Start"));
        reloadZoneFilter();
        refresh();
    }
}

void MainWindow::onResetLayout() {
    loadLayoutIntoEditor(cooling::demoLayoutSpec());
}

// ---- refreshing the views -----------------------------------------------------------------------

void MainWindow::refresh() {
    clockLabel_->setText(tr("Simulated time: %1 s").arg(controller_.elapsedSeconds(), 0, 'f', 0));
    refreshZones();
    refreshIncidents();
    refreshMaintenance();
}

void MainWindow::refreshZones() {
    const int selectedRow = zoneTable_->currentRow();
    const auto snapshots = controller_.zoneSnapshots();
    zoneTable_->setRowCount(static_cast<int>(snapshots.size()));

    for (int row = 0; row < static_cast<int>(snapshots.size()); ++row) {
        const cooling::ZoneSnapshot& zone = snapshots[static_cast<std::size_t>(row)];
        const QStringList cells = {
            QString::fromStdString(zone.id),
            statusText(zone),
            QString::number(zone.temperatureC, 'f', 1),
            QString::number(zone.heatKw, 'f', 1),
            QString::number(zone.coolingKw, 'f', 1),
            QStringLiteral("%1 / %2").arg(zone.activeUnits).arg(zone.totalUnits),
            QStringLiteral("%1 / %2").arg(zone.throttledRacks).arg(zone.totalRacks)};
        for (int column = 0; column < cells.size(); ++column) {
            auto* item = new QTableWidgetItem(cells[column]);
            item->setBackground(statusColour(zone.state));
            item->setForeground(Qt::black);
            zoneTable_->setItem(row, column, item);
        }
    }
    if (selectedRow >= 0 && selectedRow < zoneTable_->rowCount()) {
        zoneTable_->selectRow(selectedRow);
    }
}

void MainWindow::refreshIncidents() {
    const std::string zoneId = zoneFilter_->currentData().toString().toStdString();
    const auto rows = incidents_.history(zoneId);
    incidentTable_->setRowCount(static_cast<int>(rows.size()));

    // Newest first.
    for (int row = 0; row < static_cast<int>(rows.size()); ++row) {
        const cooling::IncidentRow& entry = rows[rows.size() - 1 - static_cast<std::size_t>(row)];
        incidentTable_->setItem(row, 0, new QTableWidgetItem(QString::number(entry.timestampSeconds, 'f', 0)));
        incidentTable_->setItem(row, 1, new QTableWidgetItem(QString::fromStdString(entry.type)));
        incidentTable_->setItem(row, 2, new QTableWidgetItem(QString::fromStdString(entry.zoneId)));
        incidentTable_->setItem(row, 3, new QTableWidgetItem(QString::fromStdString(entry.description)));
    }
}

void MainWindow::refreshMaintenance() {
    const int selectedRow = failedTable_->currentRow();
    const auto rows = controller_.failedUnits();
    failedTable_->setRowCount(static_cast<int>(rows.size()));
    for (int row = 0; row < static_cast<int>(rows.size()); ++row) {
        const cooling::FailedUnitRow& unit = rows[static_cast<std::size_t>(row)];
        failedTable_->setItem(row, 0, new QTableWidgetItem(QString::fromStdString(unit.zoneId)));
        failedTable_->setItem(row, 1, new QTableWidgetItem(QString::fromStdString(unit.unitId)));
        failedTable_->setItem(row, 2, new QTableWidgetItem(unit.maintenanceLogged ? tr("Logged") : tr("Not logged")));
    }
    if (selectedRow >= 0 && selectedRow < failedTable_->rowCount()) {
        failedTable_->selectRow(selectedRow);
    }
}

void MainWindow::refreshPolicies() {
    // Changing the combo boxes in code must not look like the operator choosing a policy.
    const QSignalBlocker throttlingBlocker(throttlingCombo_);
    const QSignalBlocker failoverBlocker(failoverCombo_);
    fillCombo(throttlingCombo_, controller_.throttlingPolicyNames());
    fillCombo(failoverCombo_, controller_.failoverStrategyNames());
    throttlingCombo_->setCurrentText(QString::fromStdString(controller_.currentThrottlingPolicy()));
    failoverCombo_->setCurrentText(QString::fromStdString(controller_.currentFailoverStrategy()));
}

void MainWindow::reloadZoneFilter() {
    const QSignalBlocker blocker(zoneFilter_);
    zoneFilter_->clear();
    zoneFilter_->addItem(tr("All zones"), QString());
    for (const std::string& id : incidents_.zoneIds()) {
        zoneFilter_->addItem(QString::fromStdString(id), QString::fromStdString(id));
    }
}

void MainWindow::loadLayoutIntoEditor(const std::vector<cooling::ZoneSpecDto>& layout) {
    layoutTable_->setRowCount(static_cast<int>(layout.size()));
    for (int row = 0; row < static_cast<int>(layout.size()); ++row) {
        const cooling::ZoneSpecDto& zone = layout[static_cast<std::size_t>(row)];
        layoutTable_->setItem(row, 0, new QTableWidgetItem(QString::fromStdString(zone.id)));
        layoutTable_->setItem(row, 1, new QTableWidgetItem(formatRacks(zone.racks)));
        layoutTable_->setItem(row, 2, new QTableWidgetItem(formatUnits(zone.units)));
    }
}

void MainWindow::showResult(const cooling::OperationResult& result) {
    if (result.ok) {
        statusBar()->showMessage(QString::fromStdString(result.message), 6000);
    } else {
        QMessageBox::warning(this, tr("Cooling Simulator"), QString::fromStdString(result.message));
    }
}
