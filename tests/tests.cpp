#include "window.h"
#include <QtTest>
#include <QtWidgets>
#include <QSqlError>

class ClinicTests : public QObject {
    Q_OBJECT
    QTemporaryDir temp;
    Database db;
    QString path;
    Patient patient{"","000000200001010028","陈小样","男",QDate(2000,1,1),175,68,"10000000002"};
    QVariant scalar(const QString &sql,const QVariantList &values={}) {
        QSqlQuery q;
        if (!db.read(sql,values,q) || !q.next()) return {};
        return q.value(0);
    }
    static void shot(QWidget &w,const QString &name) {
        const QString dir=qEnvironmentVariable("CLINIC_SHOTS");
        if (!dir.isEmpty()) {
            QCoreApplication::processEvents();
            QVERIFY(w.grab().save(dir+"/"+name+".png"));
        }
    }
    static void answer(QMessageBox::StandardButton choice,const QString &snap={}) {
        QTimer::singleShot(0,[choice,snap]{
            auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            QVERIFY(box);
            if (!snap.isEmpty()) shot(*box,snap);
            box->button(choice)->click();
        });
    }
private slots:
    void initTestCase() {
        QVERIFY(temp.isValid());
        path=temp.filePath("lab.sqlite"); QVERIFY2(db.open(path),qPrintable(db.error()));
    }
    void connectionFailure() {
        Database other;
        QVERIFY(!other.open(path+"/impossible/db.sqlite")); QVERIFY(!other.error().isEmpty());
    }
    void credentials() {
        QVERIFY(db.signup("测试用户","test","abc123"));
        QVERIFY(!db.signup("同名用户","TEST","abc123"));
        QVERIFY(!db.login("admin","bad")); QVERIFY(!db.login("missing","abc123"));
        QVERIFY(db.login("test","abc123")); QVERIFY(db.login("admin","123456"));
    }
    void emptyFilter() {
        QSqlQuery q;
        QVERIFY(db.patients(QString(),q)); QVERIFY(q.next());
    }
    void patientLifecycle() {
        Patient empty=patient; empty.name=" "; QVERIFY(!db.savePatient(empty));
        QVERIFY(db.savePatient(patient)); QVERIFY(!db.savePatient(patient));
        const QString id=scalar("SELECT ID FROM Patient WHERE ID_CARD=?",{patient.card}).toString();
        const auto created=scalar("SELECT CREATEDTIMESTAMP FROM Patient WHERE ID=?",{id});
        QVERIFY(!id.isEmpty()); QVERIFY(created.isValid());
        Patient changed; QVERIFY(db.loadPatient(id,changed)); changed.name="林'样%"; QVERIFY(db.savePatient(changed));
        QSqlQuery q; QVERIFY(db.patients("'样%",q)); QVERIFY(q.next()); QCOMPARE(q.value(0).toString(),id);q.finish();
        QCOMPARE(scalar("SELECT CREATEDTIMESTAMP FROM Patient WHERE ID=?",{id}),created);
        Database reopened; QVERIFY(reopened.open(path)); Patient persisted;
        QVERIFY(reopened.loadPatient(id,persisted)); QCOMPARE(persisted.name,changed.name);
        QVERIFY(db.deletePatient(id)); QVERIFY(!db.loadPatient(id,persisted));
        QCOMPARE(scalar("SELECT count(*) FROM History").toInt(),3);
    }
    void foreignKeyAndAtomicAudit() {
        QVERIFY(!db.change("DELETE FROM Department WHERE ID=?",{"dept-a"},"删除被引用科室"));
        QCOMPARE(scalar("SELECT count(*) FROM Department WHERE ID='dept-a'").toInt(),1);
        QSqlQuery q;
        QVERIFY(db.read("CREATE TEMP TRIGGER stop_audit BEFORE INSERT ON History BEGIN SELECT RAISE(ABORT,'audit test'); END",{},q));
        QVERIFY(!db.savePatient(patient));
        QCOMPARE(scalar("SELECT count(*) FROM Patient WHERE ID_CARD=?",{patient.card}).toInt(),0);
        QVERIFY(db.read("DROP TRIGGER stop_audit",{},q));
    }
    void directoryWorkflow() {
        Window w(db); w.show();
        w.findChild<QLineEdit*>("password")->setText("123456");
        w.findChild<QPushButton*>("login")->click();
        auto press=[&](const QString &text){
            for (auto *b:w.findChildren<QPushButton*>())
                if (b->isVisible() && b->text()==text) { b->click(); return; }
            QFAIL("Missing action");
        };
        auto visibleTable=[&]()->QTableView* {
            for (auto *v:w.findChildren<QTableView*>()) if (v->isVisible()) return v;
            return nullptr;
        };
        auto form=[&](const QStringList &values) {
            QTimer::singleShot(0,[values]{
                auto *dlg=qobject_cast<QDialog*>(QApplication::activeModalWidget()); QVERIFY(dlg);
                auto edits=dlg->findChildren<QLineEdit*>();
                QCOMPARE(edits.size(),values.size());
                for (int i=0;i<values.size();++i) edits[i]->setText(values[i]);
                dlg->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Save)->click();
            });
        };
        press("科室管理"); form({"教学科"}); press("新增");
        QCOMPARE(scalar("SELECT count(*) FROM Department WHERE NAME='教学科'").toInt(),1);
        auto select=[&](int column,const QString &value){
            auto *t=visibleTable(); QVERIFY(t);
            for (int row=0;row<t->model()->rowCount();++row)
                if (t->model()->index(row,column).data()==value) { t->selectRow(row);return; }
            QFAIL("Missing directory row");
        };
        select(1,"教学科"); form({"教学二科"}); press("修改");
        select(1,"教学二科"); answer(QMessageBox::Yes); press("删除");
        QCOMPARE(scalar("SELECT count(*) FROM Department WHERE NAME='教学二科'").toInt(),0);
        w.findChild<QToolBar*>()->actions().first()->trigger();press("医生管理");
        form({"D099","方示例"});press("新增"); select(1,"D099");
        form({"D099","方样本"});press("修改"); select(2,"方样本");
        answer(QMessageBox::Yes);press("删除");
        QCOMPARE(scalar("SELECT count(*) FROM Doctor WHERE EMPLOYEENO='D099'").toInt(),0);
        w.findChild<QToolBar*>()->actions().last()->trigger();
        QTimer::singleShot(0,[]{
            auto *dlg=qobject_cast<QDialog*>(QApplication::activeModalWidget());QVERIFY(dlg);
            auto e=dlg->findChildren<QLineEdit*>();QCOMPARE(e.size(),3);
            e[0]->setText("演示用户");e[1]->setText("demo2");e[2]->setText("demo123");
            dlg->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Save)->click();
        });
        w.findChild<QPushButton*>("register")->click();
        QCOMPARE(w.findChild<QLineEdit*>("username")->text(),QString("demo2"));
        QVERIFY(db.login("demo2","demo123"));QVERIFY(db.login("admin","123456"));
    }
    void interfaceWorkflow() {
        Window w(db);w.show();QTest::qWait(25);
        auto edit=[&](const char *id){return w.findChild<QLineEdit*>(id);};
        auto click=[&](const char *id){w.findChild<QPushButton*>(id)->click();};
        auto homeButton=[&](const QString &title){
            for (auto *b:w.findChildren<QPushButton*>()) if (b->isVisible() && b->text()==title) {b->click();return;}
            QFAIL("Home button missing");
        };
        edit("password")->setText("bad"); answer(QMessageBox::Ok,"wrong-login"); click("login");
        edit("password")->setText("123456");shot(w,"login");click("login");shot(w,"home");
        homeButton("患者管理"); auto *table=w.findChild<QTableView*>("patientTable");
        QCOMPARE(table->model()->rowCount(),1);shot(w,"list");
        edit("search")->setText("无此患者");click("find");QCOMPARE(table->model()->rowCount(),0);shot(w,"empty");
        click("add"); answer(QMessageBox::Ok,"required");click("save");
        edit("patientName")->setText(patient.name);edit("card")->setText(patient.card);edit("phone")->setText(patient.phone);
        for(auto *spin:w.findChildren<QDoubleSpinBox*>()) spin->setValue(spin->suffix().contains("cm")?175:68);
        shot(w,"add");click("save");QCOMPARE(table->model()->rowCount(),2);
        edit("search")->setText(patient.name);click("find");QCOMPARE(table->model()->rowCount(),1);
        table->selectRow(0);shot(w,"before");click("edit");edit("phone")->setText("10000000009");shot(w,"edit");click("save");
        edit("search")->setText(patient.name);click("find");table->selectRow(0);
        QCOMPARE(table->model()->index(0,7).data().toString(),QString("10000000009"));shot(w,"after");
        answer(QMessageBox::No,"confirm");click("delete");QCOMPARE(table->model()->rowCount(),1);
        answer(QMessageBox::Yes);click("delete");QCOMPARE(table->model()->rowCount(),0);
        auto *bar=w.findChild<QToolBar*>();bar->actions().first()->trigger();
        homeButton("医生管理");
        QTableView *doctors=nullptr;
        for(auto *v:w.findChildren<QTableView*>()) if(v->isVisible()) doctors=v;
        QVERIFY(doctors);QCOMPARE(doctors->model()->rowCount(),1);
        const auto cell=doctors->model()->index(0,3);doctors->edit(cell);
        auto *combo=doctors->findChild<QComboBox*>();QVERIFY(combo);
        combo->setCurrentIndex(combo->findData("dept-b"));QTest::keyClick(combo,Qt::Key_Return);
        QTRY_COMPARE(doctors->model()->index(0,3).data().toString(),QString("外科"));shot(w,"doctor");
        bar->actions().first()->trigger();homeButton("科室管理");shot(w,"dept");
        bar->actions().first()->trigger();homeButton("操作日志");shot(w,"history");
    }
};
QTEST_MAIN(ClinicTests)
#include "tests.moc"
