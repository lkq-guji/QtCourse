#pragma once
#include <QWidget>
class Database;
class QLineEdit;
class QSqlQueryModel;
class QTableView;
class QLabel;

class DirectoryPage : public QWidget {
public:
    enum Kind { Departments, Doctors, History };
    DirectoryPage(Database &database, Kind kind);
    void refresh();
private:
    Database &db;
    Kind kind;
    QLineEdit *search;
    QTableView *table;
    QSqlQueryModel *model;
    QLabel *count;
    void edit(bool create);
    void erase();
};
