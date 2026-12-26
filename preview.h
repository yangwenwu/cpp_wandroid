#pragma once
#include "reader_ui.h"

namespace Ui {
class Preview : public QWidget {
public:
    explicit Preview(QWidget *parent) : QWidget(parent), panel(this), slide(&panel, "pos")
    {
        hide();
        setFocusPolicy(Qt::StrongFocus);
        panel.setObjectName("drawer");
        auto *column = new QVBoxLayout(&panel);
        column->setContentsMargins(24, 24, 24, 24);
        column->setSpacing(16);
        auto *header = new QHBoxLayout;
        auto *caption = new QLabel("文章预览");
        caption->setFont(type(17, QFont::Bold));
        header->addWidget(caption);
        header->addStretch();
        auto *close = new QPushButton("关闭  Esc");
        close->setObjectName("flat");
        header->addWidget(close);
        column->addLayout(header);
        image.setAlignment(Qt::AlignCenter);
        column->addWidget(&image);
        content.setOpenLinks(false);
        connect(&content, &QTextBrowser::anchorClicked, this, [this](const QUrl &target) {
            if (target.scheme() == "article" && viewArticle) viewArticle(target.path().toInt());
        });
        column->addWidget(&content, 1);
        auto *actions = new QHBoxLayout;
        actions->addWidget(&copy);
        alternate.hide();
        alternate.setCursor(Qt::PointingHandCursor);
        actions->addWidget(&alternate);
        read.setObjectName("primary");
        actions->addWidget(&read, 1);
        column->addLayout(actions);
        for (auto *button : {close, &copy, &read}) button->setCursor(Qt::PointingHandCursor);
        slide.setDuration(260);
        slide.setEasingCurve(QEasingCurve::OutCubic);
        connect(close, &QPushButton::clicked, this, &Preview::dismiss);
        connect(&copy, &QPushButton::clicked, this, [this] {
            QApplication::clipboard()->setText(url);
            copy.setText("已复制");
        });
        auto *escape = new QShortcut(QKeySequence(Qt::Key_Escape), this);
        escape->setContext(Qt::WidgetWithChildrenShortcut);
        connect(escape, &QShortcut::activated, this, &Preview::dismiss);
        connect(&slide, &QPropertyAnimation::finished, this, [this] {
            if (closing) hide();
        });
    }

    void present(const QModelIndex &index, const QString &description)
    {
        const auto entry = index.data(Qt::UserRole).toJsonObject();
        url = entry.value("link").toString();
        copy.setText("复制链接");
        copy.setEnabled(!url.isEmpty());
        read.setEnabled(!url.isEmpty());
        alternate.setEnabled(!url.isEmpty());
        setGeometry(parentWidget()->rect());
        const auto picture = asset(artwork(index) + ".jpg");
        QPixmap hero(720, 300);
        hero.fill(Qt::transparent);
        QPainter p(&hero);
        p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        QPainterPath clip;
        clip.addRoundedRect(hero.rect(), 24, 24);
        p.setClipPath(clip);
        drawCover(p, hero.rect(), picture);
        p.end();
        hero.setDevicePixelRatio(2);
        image.setPixmap(hero);
        QString html = "<h2 style='color:#f1f5ff'>" + index.data().toString().toHtmlEscaped() + "</h2>";
        html += "<p style='color:#6cf1cb'>" + index.data(Qt::UserRole+2).toString().toHtmlEscaped() + "</p>";
        html += "<p>" + index.data(Qt::UserRole+1).toString().toHtmlEscaped() + "</p>";
        if (!description.isEmpty()) html += "<p style='line-height:160%'>" + description.toHtmlEscaped() + "</p>";
        html += "<p style='color:#92a6c5'>" + QUrl(url).host().toHtmlEscaped() + "</p>";
        // Suggest related entries already in this feed, without sending another request.
        QString links;
        int count = 0;
        const auto *model = index.model();
        const auto category = index.data(Qt::UserRole+2).toString();
        for (int offset = 1; offset < model->rowCount() && count < 3; ++offset) {
            const auto next = model->index((index.row()+offset) % model->rowCount(), 0);
            if (category.isEmpty() || next.data(Qt::UserRole+2).toString() != category) continue;
            links += QString("<p><a style='color:#bdd6ff;text-decoration:none' href='article:%1'>%2</a></p>")
                         .arg(next.row()).arg(next.data().toString().toHtmlEscaped());
            ++count;
        }
        if (count) html += "<br/><b style='color:#68e7c9'>同类文章</b>" + links;
        content.setHtml(html);
        content.moveCursor(QTextCursor::Start);
        if (isVisible() && !closing) return;
        slide.stop();
        closing = false;
        show();
        raise();
        setFocus();
        slide.setStartValue(QPoint(width(), 0));
        slide.setEndValue(QPoint(width()-panel.width(), 0));
        slide.start();
    }

    void dismiss()
    {
        if (closing || !isVisible()) return;
        closing = true;
        slide.stop();
        slide.setStartValue(panel.pos());
        slide.setEndValue(QPoint(width(), 0));
        slide.start();
    }

    std::function<void(int)> viewArticle;
    QString url;
    QPushButton *alternateButton() { return &alternate; }
    QPushButton *openButton() { return &read; }
protected:
    void resizeEvent(QResizeEvent *) override
    {
        panel.setGeometry(width()-426, 0, 426, height());
        image.setVisible(height() > 590);
        if (slide.state() == QAbstractAnimation::Running)
            slide.setEndValue(QPoint(closing ? width() : width()-panel.width(), 0));
    }
    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->pos().x() < panel.x()) dismiss();
    }
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect(), QColor(3, 8, 18, 163));
    }
private:
    QFrame panel;
    QPropertyAnimation slide;
    bool closing = false;
    QLabel image;
    QTextBrowser content;
    QPushButton alternate, copy{"复制链接"}, read{"打开原文"};
};
}
