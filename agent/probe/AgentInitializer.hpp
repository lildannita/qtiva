#pragma once

#include <QObject>

namespace qtiva::agent {
class AgentInitializer final : public QObject {
    Q_OBJECT
public:
    AgentInitializer() noexcept;
private slots:
    void initAgent() noexcept;
};
} // namespace qtiva::agent
