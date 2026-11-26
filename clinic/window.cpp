#include "window.h"
#include "directory.h"
#include <QtWidgets>
#include <QSqlQueryModel>

static QPushButton *button(const QString &label, const char *id = "")
{
    auto *b = new QPushButton(label);
    b->setObjectName(id);
    return b;
}

static QLineEdit *field(const char *id)
{
    auto *edit = new QLineEdit;
    edit->setObjectName(id);
    return edit;
}

Window::Window(Database &database) : db(database)
{
    resize(900,550);
    setWindowTitle("诊疗信息管理 · 实验三");
    auto *bar = addToolBar("导航");
    bar->setMovable(false);
    back = bar->addAction("‹  返回",this,[this]{ previous(); });
    title = new QLabel;
    bar->addWidget(title);
    auto *space = new QWidget;
    space->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Preferred);
    bar->addWidget(space);
    signOut = bar->addAction("退出登录",this,[this]{
        db.logout(); password->clear(); showPage(loginPage);
    });
    pages = new QStackedWidget;
    setCentralWidget(pages);
    loginPage = makeLogin();
    patientPage = makeList();
    editPage = makeEdit();
    departments = new DirectoryPage(db,DirectoryPage::Departments);
    doctors = new DirectoryPage(db,DirectoryPage::Doctors);
    history = new DirectoryPage(db,DirectoryPage::History);
    homePage = makeHome();
    for (QWidget *p : QList<QWidget*>{loginPage,homePage,patientPage,editPage,departments,doctors,history})
        pages->addWidget(p);
    status = new QLabel;
    statusBar()->addWidget(status);
    statusBar()->addPermanentWidget(new QLabel("刘楷钦  ·  2024414290221"));
    setStyleSheet("QMainWindow,QStackedWidget{background:#f4f7f8} QToolBar{background:#e5f0ee;padding:8px;spacing:12px}"
        "QToolBar QLabel,QLabel#heading{font-size:17px;font-weight:600;color:#145951}"
        "QPushButton{padding:6px 14px} QLineEdit,QComboBox,QDateEdit,QDoubleSpinBox{min-height:26px}"
        "QHeaderView::section{background:#deebe8;padding:6px;border:0px} QTableView{gridline-color:#e5ecea}"
        "QStatusBar{background:#e5f0ee}");
    showPage(loginPage);
}

void Window::showPage(QWidget *page)
{
    pages->setCurrentWidget(page);
    title->setText(page->windowTitle());
    back->setVisible(page!=loginPage && page!=homePage);
    signOut->setVisible(page!=loginPage);
    status->setText(page==loginPage ? "尚未登录" : "当前用户  " + username->text());
    if (page==patientPage) refreshPatients();
    if (auto *dir=dynamic_cast<DirectoryPage*>(page)) dir->refresh();
}

void Window::previous()
{
    showPage(pages->currentWidget()==editPage ? patientPage : homePage);
}

void Window::notifyError() { QMessageBox::warning(this,"操作提示",db.error()); }

QWidget *Window::makeLogin()
{
    auto *page = new QWidget;
    page->setWindowTitle("登录");
    auto *outer = new QVBoxLayout(page);
    outer->setAlignment(Qt::AlignCenter);
    auto *panel = new QWidget;
    panel->setFixedWidth(390);
    auto *form = new QFormLayout(panel);
    auto *heading = new QLabel("诊疗信息管理系统");
    heading->setObjectName("heading");
    form->addRow(heading);
    username = field("username"); username->setText("admin");
    password = field("password"); password->setEchoMode(QLineEdit::Password);
    form->addRow("用户名",username); form->addRow("密码",password);
    auto *login = button("登录","login"), *reg = button("注册","register");
    form->addRow(reg,login);
    outer->addWidget(panel);
    connect(password,&QLineEdit::returnPressed,login,&QPushButton::click);
    connect(login,&QPushButton::clicked,this,[this]{
        if (!db.login(username->text(),password->text())) { notifyError(); return; }
        password->clear(); showPage(homePage);
    });
    connect(reg,&QPushButton::clicked,this,[this]{
        QDialog dialog(this); dialog.setWindowTitle("注册用户");
        QFormLayout form(&dialog); QLineEdit fullname, account, secret;
        secret.setEchoMode(QLineEdit::Password);
        form.addRow("姓名",&fullname); form.addRow("用户名",&account); form.addRow("密码（至少6位）",&secret);
        QDialogButtonBox buttons(QDialogButtonBox::Save|QDialogButtonBox::Cancel);
        form.addRow(&buttons);
        connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
        connect(&buttons,&QDialogButtonBox::accepted,&dialog,[&]{
            if (db.signup(fullname.text(),account.text(),secret.text())) dialog.accept(); else notifyError();
        });
        if (dialog.exec()==QDialog::Accepted) {username->setText(account.text());password->setFocus();}
    });
    return page;
}

QWidget *Window::makeHome()
{
    auto *page = new QWidget;
    page->setWindowTitle("欢迎");
    auto *grid = new QGridLayout(page);
    grid->setAlignment(Qt::AlignCenter);
    int i=0;
    for (QWidget *target : QList<QWidget*>{patientPage,doctors,departments,history}) {
        auto *b=button(target->windowTitle()); b->setMinimumSize(180,68);
        grid->addWidget(b,i/2,i%2); ++i;
        connect(b,&QPushButton::clicked,this,[this,target]{showPage(target);});
    }
    return page;
}

QWidget *Window::makeList()
{
    auto *page=new QWidget; page->setWindowTitle("患者管理");
    auto *layout=new QVBoxLayout(page);
    auto *tools=new QHBoxLayout; layout->addLayout(tools);
    search=field("search"); search->setPlaceholderText("姓名、身份证号或手机号");
    auto *find=button("查询","find"), *add=button("新增","add");
    editButton=button("修改","edit"); deleteButton=button("删除","delete");
    tools->addWidget(search,1);
    for (auto *b : {find,add,editButton,deleteButton}) tools->addWidget(b);
    table=new QTableView; table->setObjectName("patientTable");
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setAlternatingRowColors(true);
    model=new QSqlQueryModel(table); table->setModel(model);
    layout->addWidget(table); count=new QLabel; layout->addWidget(count);
    connect(find,&QPushButton::clicked,this,&Window::refreshPatients);
    connect(search,&QLineEdit::returnPressed,find,&QPushButton::click);
    connect(add,&QPushButton::clicked,this,[this]{editPatient({});});
    connect(editButton,&QPushButton::clicked,this,[this]{editPatient(selectedId());});
    connect(table,&QTableView::doubleClicked,this,[this]{editPatient(selectedId());});
    connect(table->selectionModel(),&QItemSelectionModel::selectionChanged,this,[this]{
        const bool selected=!selectedId().isEmpty();
        editButton->setEnabled(selected); deleteButton->setEnabled(selected);
    });
    connect(deleteButton,&QPushButton::clicked,this,[this]{
        const QString id=selectedId();
        if (id.isEmpty()) return;
        const auto patientName=model->index(table->currentIndex().row(),1).data().toString();
        if (QMessageBox::question(this,"删除确认","确定删除患者“"+patientName+"”？",
            QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes) return;
        if (!db.deletePatient(id)) notifyError();
        refreshPatients();
    });
    return page;
}

QString Window::selectedId() const
{
    const int row=table->currentIndex().row();
    return row<0 ? QString() : model->index(row,0).data().toString();
}

void Window::refreshPatients()
{
    QSqlQuery query;
    if (!db.patients(search->text().trimmed(),query)) {notifyError();return;}
    model->setQuery(std::move(query));
    const QStringList labels{"编号","姓名","性别","出生日期","年龄","身高/cm","体重/kg","手机号","身份证","创建时间"};
    for (int i=0;i<labels.size();++i) model->setHeaderData(i,Qt::Horizontal,labels[i]);
    table->hideColumn(0); table->resizeColumnsToContents();
    editButton->setEnabled(false); deleteButton->setEnabled(false);
    while (model->canFetchMore()) model->fetchMore();
    count->setText(model->rowCount() ? QString("共 %1 条患者记录").arg(model->rowCount()) : "未找到匹配患者");
}

QWidget *Window::makeEdit()
{
    auto *page=new QWidget; page->setWindowTitle("患者信息");
    auto *outer=new QVBoxLayout(page); outer->setAlignment(Qt::AlignCenter);
    auto *panel=new QWidget; panel->setMinimumWidth(430); outer->addWidget(panel);
    auto *form=new QFormLayout(panel);
    name=field("patientName"); card=field("card"); phone=field("phone");
    sex=new QComboBox; sex->addItems({"男","女","未说明"});
    birth=new QDateEdit; birth->setDisplayFormat("yyyy-MM-dd"); birth->setCalendarPopup(true);
    birth->setMaximumDate(QDate::currentDate());
    height=new QDoubleSpinBox; height->setRange(0.1,300); height->setSuffix(" cm");
    weight=new QDoubleSpinBox; weight->setRange(0.1,600); weight->setSuffix(" kg");
    form->addRow("姓名",name); form->addRow("身份证号",card); form->addRow("性别",sex);
    form->addRow("出生日期",birth); form->addRow("身高",height); form->addRow("体重",weight); form->addRow("手机号",phone);
    auto *save=button("保存","save"),*cancel=button("取消","cancel"); form->addRow(cancel,save);
    connect(cancel,&QPushButton::clicked,this,[this]{showPage(patientPage);});
    connect(save,&QPushButton::clicked,this,[this]{
        Patient p{currentId,card->text().trimmed().toUpper(),name->text().trimmed(),sex->currentText(),
                  birth->date(),height->value(),weight->value(),phone->text().trimmed()};
        if (!db.savePatient(p)) { notifyError(); return; }
        search->clear(); showPage(patientPage);
    });
    return page;
}

void Window::editPatient(const QString &id)
{
    Patient p;
    p.birth=QDate(2000,1,1); p.sex="未说明"; p.height=165; p.weight=60;
    if (!id.isEmpty() && !db.loadPatient(id,p)) {notifyError(); return;}
    currentId=id; name->setText(p.name); card->setText(p.card); phone->setText(p.phone);
    sex->setCurrentText(p.sex); birth->setDate(p.birth); height->setValue(p.height); weight->setValue(p.weight);
    editPage->setWindowTitle(id.isEmpty()?"新增患者":"修改患者");
    showPage(editPage); name->setFocus();
}
