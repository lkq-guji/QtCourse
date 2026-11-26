#pragma once
#include <QMainWindow>
#include "database.h"
class QStackedWidget;
class QLineEdit;
class QLabel;
class QPushButton;
class QComboBox;
class QDateEdit;
class QDoubleSpinBox;
class QTableView;
class QSqlQueryModel;
class DirectoryPage;

class Window : public QMainWindow {
public:
    explicit Window(Database &database);
private:
    Database &db;
    QStackedWidget *pages;
    QWidget *loginPage, *homePage, *patientPage, *editPage;
    DirectoryPage *departments, *doctors, *history;
    QAction *back, *signOut;
    QLabel *title, *status, *count;
    QLineEdit *username, *password, *search, *name, *card, *phone;
    QDateEdit *birth;
    QComboBox *sex;
    QDoubleSpinBox *height, *weight;
    QTableView *table;
    QSqlQueryModel *model;
    QPushButton *editButton, *deleteButton;
    QString currentId;
    void showPage(QWidget *page);
    void previous();
    void refreshPatients();
    void editPatient(const QString &id);
    QString selectedId() const;
    void notifyError();
    QWidget *makeLogin();
    QWidget *makeHome();
    QWidget *makeList();
    QWidget *makeEdit();
};

