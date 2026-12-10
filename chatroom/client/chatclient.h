#pragma once

#include <QMainWindow>
#include <QTcpSocket>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;

class ChatClient final : public QMainWindow
{
    Q_OBJECT
public:
    explicit ChatClient(QWidget *parent = nullptr);

private:
    enum class Session { Offline, Connecting, Online, Leaving };
    void join();
    void leave();
    void readMessages();
    void handleMessage(const QJsonObject &message);
    void updateUsers(const QJsonArray &users);
    void sendMessage();
    void setSession(Session next);
    void setStatus(const QString &text);

    QTcpSocket socket_;
    Session session_ = Session::Offline;
    QString nickname_;
    QLineEdit *host_;
    QSpinBox *port_;
    QLineEdit *name_;
    QPushButton *join_;
    QPushButton *leave_;
    QLabel *status_;
    QPlainTextEdit *messages_;
    QListWidget *users_;
    QComboBox *recipient_;
    QLineEdit *text_;
    QPushButton *send_;
};
