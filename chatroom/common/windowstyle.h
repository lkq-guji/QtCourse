#pragma once

#include <QApplication>

inline void applyWindowStyle(QApplication &app)
{
    app.setStyle(QStringLiteral("Fusion"));
    app.setStyleSheet(QStringLiteral(R"(
        QMainWindow { background: #eef3f8; }
        QWidget { color: #17283e; font-size: 13px; }
        QLabel#heading { color: #112945; font-size: 26px; font-weight: 700; }
        QLabel#muted, QLabel#connection { color: #4b6581; }
        QPlainTextEdit, QListWidget, QLineEdit, QSpinBox, QComboBox {
            background: #ffffff; border: 1px solid #bccbdb; border-radius: 5px;
            padding: 6px;
        }
        QLineEdit:focus, QSpinBox:focus, QComboBox:focus, QListWidget:focus {
            border: 1px solid #2563a6;
        }
        QPlainTextEdit, QListWidget { selection-background-color: #245d9a; }
        QPushButton {
            background: #ffffff; border: 1px solid #b2c4d8; border-radius: 5px;
            padding: 7px 14px;
        }
        QPushButton:hover { background: #e9f1fa; }
        QPushButton:focus { border: 1px solid #164881; }
        QPushButton#primary { color: white; background: #245d9a; border-color: #245d9a; }
        QPushButton#primary:hover { background: #1c4c82; }
        QPushButton:disabled, QPushButton#primary:disabled {
            color: #53677e; background: #e3ebf3; border-color: #cbd8e5;
        }
    )"));
}
