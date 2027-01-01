#pragma once

#include "ConfigurationStore.h"

#include <QMainWindow>
#include <QObject>

#include <memory>

// Switches between the configuration window and the mod window.
// Only one of them is open at a time.
class WindowController : public QObject
{
    Q_OBJECT

public:
    explicit WindowController(const ConfigurationStore &store, QObject *parent = nullptr);

    // Opens the most recent configuration, or the configuration window if there is none.
    void start();
    void showConfigurations();
    void openConfiguration(const Configuration &configuration);

private:
    // Windows are replaced from their own signals, so they must be deleted later.
    struct DeleteLater
    {
        void operator()(QObject *object) const { object->deleteLater(); }
    };
    using WindowPointer = std::unique_ptr<QMainWindow, DeleteLater>;

    void replaceWindow(WindowPointer window);

    const ConfigurationStore &m_store;
    WindowPointer m_window;
};
