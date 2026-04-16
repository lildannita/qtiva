#pragma once

#include <QObject>

namespace qtiva::agent {
class AgentInitializer final : public QObject {
    Q_OBJECT
public:
    AgentInitializer() noexcept;
private slots:
    void initAgent() noexcept;

private:
#ifdef Q_OS_ANDROID
    int androidLaunchEnvRetryCount_ = 0;
#endif
};
} // namespace qtiva::agent
