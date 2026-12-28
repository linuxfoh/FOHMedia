#pragma once

#include <QCoreApplication>
#include <QEvent>
#include <QPointer>
#include <QQuickWindow>

// QApplication::event(QEvent::Quit) in QtWidgets only checks topLevelWidgets() and skips
// QGuiApplication::event(QEvent::Quit), so macOS Cmd+Q / Menu Quit / Dock Quit never asks
// QML QQuickWindows before terminating. Forwarding QEvent::Quit to the main QQuickWindow
// lets Main.qml's existing onClosing confirmation dialog veto termination cleanly.
class QuitEventFilter final : public QObject {
public:
    explicit QuitEventFilter(QQuickWindow* mainWindow, QObject* parent = nullptr)
        : QObject(parent), m_mainWindow(mainWindow) {}

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (watched == QCoreApplication::instance() && event && event->type() == QEvent::Quit) {
            if (m_mainWindow && m_mainWindow->handle() && !m_mainWindow->close()) {
                m_mainWindow->raise();
                m_mainWindow->requestActivate();
                event->ignore();
                return true;
            }
        }
        return QObject::eventFilter(watched, event);
    }

private:
    QPointer<QQuickWindow> m_mainWindow;
};
