#include "directory.h"
#include "database.h"
#include <QtWidgets>
#include <QSqlQueryModel>

// Doctors keep the department's primary key. The delegate displays its name.
class DoctorModel : public QSqlQueryModel {
public:
    DoctorModel(Database &database, DirectoryPage *page) : QSqlQueryModel(page),db(database),page(page) {}
    Qt::ItemFlags flags(const QModelIndex &index) const override {
        auto f=QSqlQueryModel::flags(index);
        return index.isValid() && index.column()==3 ? f|Qt::ItemIsEditable : f;
    }
    bool setData(const QModelIndex &cell,const QVariant &value,int role) override {
        if (cell.column()!=3 || role!=Qt::EditRole) return false;
        if (index(cell.row(),4).data()==value) return true;
        if (!db.change("UPDATE Doctor SET DEPARTMENT_ID=? WHERE ID=?",{value,index(cell.row(),0).data()},
                       "调整医生科室 "+index(cell.row(),2).data().toString())) {
            QMessageBox::warning(page,"修改科室",db.error()); return false;
        }
        QTimer::singleShot(0,page,&DirectoryPage::refresh);
        return true;
    }
private:
    Database &db;
    DirectoryPage *page;
};

static bool fillDepartments(Database &db,QComboBox *combo)
{
    QSqlQuery q;
    if (!db.read("SELECT ID,NAME FROM Department ORDER BY NAME",{},q)) return false;
    while (q.next()) combo->addItem(q.value(1).toString(),q.value(0));
    return true;
}

class DepartmentDelegate : public QStyledItemDelegate {
public:
    DepartmentDelegate(Database &database,QObject *parent) : QStyledItemDelegate(parent),db(database) {}
    QWidget *createEditor(QWidget *parent,const QStyleOptionViewItem &,const QModelIndex &) const override {
        auto *combo=new QComboBox(parent);
        if (!fillDepartments(db,combo)) QMessageBox::warning(parent,"读取科室失败",db.error());
        return combo;
    }
    void setEditorData(QWidget *editor,const QModelIndex &index) const override {
        auto *combo=qobject_cast<QComboBox*>(editor);
        combo->setCurrentIndex(combo->findData(index.siblingAtColumn(4).data()));
    }
    void setModelData(QWidget *editor,QAbstractItemModel *model,const QModelIndex &index) const override {
        auto *combo=qobject_cast<QComboBox*>(editor);
        if (combo->currentIndex()>=0) model->setData(index,combo->currentData(),Qt::EditRole);
    }
private:
    Database &db;
};

DirectoryPage::DirectoryPage(Database &database,Kind type) : db(database),kind(type)
{
    setWindowTitle(kind==History?"操作日志":kind==Doctors?"医生管理":"科室管理");
    auto *layout=new QVBoxLayout(this);
    auto *bar=new QHBoxLayout; layout->addLayout(bar);
    search=new QLineEdit; search->setPlaceholderText(kind==History?"按用户或操作内容查询":"输入名称或编号");
    bar->addWidget(search,1);
    auto *find=new QPushButton("查询"); bar->addWidget(find);
    connect(find,&QPushButton::clicked,this,&DirectoryPage::refresh);
    connect(search,&QLineEdit::returnPressed,this,&DirectoryPage::refresh);
    if (kind!=History) {
        auto *add=new QPushButton("新增"),*modify=new QPushButton("修改"),*del=new QPushButton("删除");
        for (auto *b:{add,modify,del}) bar->addWidget(b);
        connect(add,&QPushButton::clicked,this,[this]{edit(true);});
        connect(modify,&QPushButton::clicked,this,[this]{edit(false);});
        connect(del,&QPushButton::clicked,this,&DirectoryPage::erase);
    }
    table=new QTableView; layout->addWidget(table);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setAlternatingRowColors(true);
    model=kind==Doctors ? new DoctorModel(db,this) : new QSqlQueryModel(this);
    table->setModel(model);
    if (kind==Doctors) table->setItemDelegateForColumn(3,new DepartmentDelegate(db,table));
    count=new QLabel; layout->addWidget(count);
}

void DirectoryPage::refresh()
{
    const QString key=search->text().trimmed();
    QString sql; QVariantList args; QStringList labels;
    if (kind==Doctors) {
        sql="SELECT d.ID,d.EMPLOYEENO,d.NAME,t.NAME,t.ID FROM Doctor d JOIN Department t ON d.DEPARTMENT_ID=t.ID "
            "WHERE instr(d.NAME,?) OR instr(d.EMPLOYEENO,?) OR instr(t.NAME,?) ORDER BY d.EMPLOYEENO";
        args={key,key,key}; labels={"编号","工号","姓名","所属科室","科室编号"};
    } else if (kind==Departments) {
        sql="SELECT ID,NAME FROM Department WHERE instr(NAME,?) OR instr(ID,?) ORDER BY NAME";
        args={key,key}; labels={"编号","科室名称"};
    } else {
        sql="SELECT h.ID,h.TIMESTAMP,u.USERNAME,h.EVENT FROM History h JOIN User u ON h.USER_ID=u.ID "
            "WHERE instr(h.EVENT,?) OR instr(u.USERNAME,?) ORDER BY h.ID DESC";
        args={key,key}; labels={"序号","操作时间","操作用户","操作内容"};
    }
    QSqlQuery q;
    if (!db.read(sql,args,q)) {QMessageBox::warning(this,"查询失败",db.error());return;}
    model->setQuery(std::move(q));
    for (int i=0;i<labels.size();++i) model->setHeaderData(i,Qt::Horizontal,labels[i]);
    table->setColumnHidden(0,kind!=History);
    if (kind==Doctors) table->hideColumn(4);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    while (model->canFetchMore()) model->fetchMore();
    count->setText(QString("共 %1 条记录").arg(model->rowCount()));
}

void DirectoryPage::edit(bool create)
{
    const int row=table->currentIndex().row();
    if (!create && row<0) {QMessageBox::information(this,"修改","请先选择一行。");return;}
    const QString id=create ? Database::uuid() : model->index(row,0).data().toString();
    QDialog dlg(this); dlg.setWindowTitle((create?QString("新增"):QString("修改"))+windowTitle().left(2));
    QFormLayout form(&dlg); QLineEdit name,number; QComboBox department;
    if (kind==Doctors) {
        form.addRow("工号",&number); form.addRow("所属科室",&department);
        if (!fillDepartments(db,&department)) {QMessageBox::warning(this,"读取科室",db.error());return;}
        if (!create) {
            department.setCurrentIndex(department.findData(model->index(row,4).data()));
            number.setText(model->index(row,1).data().toString());
        }
    }
    form.addRow("名称",&name);
    if (!create) name.setText(model->index(row,kind==Doctors?2:1).data().toString());
    QDialogButtonBox buttons(QDialogButtonBox::Save|QDialogButtonBox::Cancel);
    form.addRow(&buttons);
    connect(&buttons,&QDialogButtonBox::rejected,&dlg,&QDialog::reject);
    connect(&buttons,&QDialogButtonBox::accepted,&dlg,[&]{
        const QString label=name.text().trimmed();
        if (label.isEmpty() || (kind==Doctors && (number.text().trimmed().isEmpty() || department.currentIndex()<0))) {
            QMessageBox::warning(&dlg,"无法保存","请填写全部字段。");return;
        }
        QString sql; QVariantList args;
        if (kind==Doctors) {
            sql=create?"INSERT INTO Doctor(EMPLOYEENO,NAME,DEPARTMENT_ID,ID) VALUES(?,?,?,?)":
                       "UPDATE Doctor SET EMPLOYEENO=?,NAME=?,DEPARTMENT_ID=? WHERE ID=?";
            args={number.text().trimmed(),label,department.currentData(),id};
        } else {
            sql=create?"INSERT INTO Department(NAME,ID) VALUES(?,?)":"UPDATE Department SET NAME=? WHERE ID=?";
            args={label,id};
        }
        if (!db.change(sql,args,dlg.windowTitle()+" "+label)) {QMessageBox::warning(&dlg,"无法保存",db.error());return;}
        dlg.accept();
    });
    if (dlg.exec()==QDialog::Accepted) {search->clear();refresh();}
}

void DirectoryPage::erase()
{
    const int row=table->currentIndex().row();
    if (row<0) {QMessageBox::information(this,"删除","请先选择一行。");return;}
    const QString name=model->index(row,kind==Doctors?2:1).data().toString();
    if (QMessageBox::question(this,"删除确认","确定删除“"+name+"”？",QMessageBox::Yes|QMessageBox::No,
                              QMessageBox::No)!=QMessageBox::Yes) return;
    const QString sql=kind==Doctors?"DELETE FROM Doctor WHERE ID=?":"DELETE FROM Department WHERE ID=?";
    if (!db.change(sql,{model->index(row,0).data()},"删除"+windowTitle().left(2)+" "+name))
        QMessageBox::warning(this,"删除失败",db.error());
    refresh();
}
