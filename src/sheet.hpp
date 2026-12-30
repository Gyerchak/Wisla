#pragma once
#include <QDialog>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>
struct Sheet : QDialog {
    QVBoxLayout *body;
    explicit Sheet(QWidget *parent, QString title) : QDialog(parent) {
        setWindowTitle("Wisła  /  " + title);
        resize(std::min(730, parent->width() - 20), std::min(740, parent->height() - 30));
        setStyleSheet(R"(
        QWidget {background:#f5f6ef;color:#122733;font:14px "Noto Sans";}
        QLabel#title {font-size:24px;font-weight:700;}
        QLabel#note {font-size:12px;color:#52666c;}
        QLabel#metric {background:#122733;color:#affaDA;border-radius:8px;padding:12px;font-weight:600;}
        QLabel#error {color:#963d29;font-weight:600;}
        QLineEdit,QComboBox,QSpinBox,QListWidget {background:white;color:#142d37;border:1px solid #cad7d1;border-radius:6px;padding:6px;selection-background-color:#1b7563;selection-color:white;}
        QListWidget::item {padding:5px 8px;}
        QListWidget::item:selected {background:#16715e;color:white;}
        QPushButton {border:none;background:#dfe9e2;color:#123442;font-weight:600;border-radius:8px;padding:10px 13px;}
        QPushButton:hover {background:#a5e3c9;}
        QPushButton#primary {background:#136d5e;color:white;}
        QPushButton#primary:hover {background:#195949;}
        QPushButton:disabled, QPushButton#primary:disabled {background:#e2e7e2;color:#73837b;}
        QPushButton#exit {color:#973b2f;background:#f4ddd3;}
        )");
        auto layout = new QVBoxLayout(this);
        auto scroll = new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        auto pane = new QWidget;
        scroll->setWidget(pane);
        layout->addWidget(scroll);
        body = new QVBoxLayout(pane);
        body->setContentsMargins(15, 9, 15, 12);
        body->setSpacing(10);
        label(title, "title");
    }
    QLabel *label(QString content, QString name = "note") {
        auto l = new QLabel(content);
        l->setTextFormat(Qt::PlainText);
        l->setObjectName(name);
        l->setWordWrap(true);
        body->addWidget(l);
        return l;
    }
    QHBoxLayout *row() {
        auto row = new QHBoxLayout;
        body->addLayout(row);
        return row;
    }
    QPushButton *button(QHBoxLayout *row, QString label, QString name = {}) {
        auto b = new QPushButton(label);
        b->setAutoDefault(false);
        b->setObjectName(name);
        row->addWidget(b);
        return b;
    }
};
