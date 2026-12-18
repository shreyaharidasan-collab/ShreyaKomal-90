#pragma once

#include <QMainWindow>

#include <functional>
#include <memory>
#include <string>

#include "app/IncidentQueryService.h"
#include "app/SimulationController.h"
#include "domain/IDataStore.h"

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;
class QTimer;
class QWidget;

// The operator's window, in four views (DP10): live dashboard, incident history, maintenance and
// layout configuration. It holds no business rules; it only displays snapshots and forwards what
// the operator asks for to the controller.
class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    // Builds the persistence boundary for a chosen file. Supplied by main.cpp, the composition root,
    // so this window never names a concrete store.
    using StoreFactory = std::function<std::unique_ptr<cooling::IDataStore>(const std::string& path)>;

    MainWindow(cooling::SimulationController& controller, cooling::IncidentQueryService& incidents,
               StoreFactory storeFactory, QWidget* parent = nullptr);

private slots:
    void onTimerTick();
    void onStartPause();
    void onStepOnce();
    void onSpeedChanged(int index);
    void onSimulateFailure();
    void onThrottlingChosen(int index);
    void onFailoverChosen(int index);
    void onSave();
    void onLoad();
    void onLogMaintenance();
    void onResolveIncident();
    void onAddZoneRow();
    void onRemoveZoneRow();
    void onApplyLayout();
    void onResetLayout();

private:
    QWidget* buildDashboardTab();
    QWidget* buildHistoryTab();
    QWidget* buildMaintenanceTab();
    QWidget* buildLayoutTab();

    void refresh();
    void refreshZones();
    void refreshIncidents();
    void refreshMaintenance();
    void refreshPolicies();
    void reloadZoneFilter();
    void loadLayoutIntoEditor(const std::vector<cooling::ZoneSpecDto>& layout);
    void showResult(const cooling::OperationResult& result);

    cooling::SimulationController& controller_;
    cooling::IncidentQueryService& incidents_;
    StoreFactory storeFactory_;

    QTimer* timer_;
    QLabel* clockLabel_;
    QPushButton* startPauseButton_;
    QComboBox* speedCombo_;
    QComboBox* throttlingCombo_;
    QComboBox* failoverCombo_;
    QTableWidget* zoneTable_;

    QComboBox* zoneFilter_;
    QTableWidget* incidentTable_;

    QTableWidget* failedTable_;
    QLineEdit* technicianEdit_;

    QTableWidget* layoutTable_;
};
