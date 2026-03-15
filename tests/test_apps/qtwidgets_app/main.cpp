#include <QApplication>
#include <QWidget>
#include <QVBoxLayout>
#include <QLabel>
#include <QPushButton>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName("qtwidgets_app");

    QWidget window;
    window.setObjectName("mainWindow");
    window.setWindowTitle("QtWidgets Test App");
    window.resize(400, 300);

    auto *layout = new QVBoxLayout(&window);
    layout->setAlignment(Qt::AlignCenter);

    auto *label = new QLabel("Counter: 0");
    label->setObjectName("counterText");
    label->setAlignment(Qt::AlignCenter);
    QFont font = label->font();
    font.setPixelSize(24);
    label->setFont(font);
    layout->addWidget(label);

    auto *button = new QPushButton("Click me");
    button->setObjectName("clickButton");
    layout->addWidget(button);

    int counter = 0;
    QObject::connect(button, &QPushButton::clicked, [&counter, label]() {
        counter++;
        label->setText(QString("Counter: %1").arg(counter));
    });

    window.show();
    return app.exec();
}
