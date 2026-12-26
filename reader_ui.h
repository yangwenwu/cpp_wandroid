#pragma once
#include <QtWidgets>

namespace Ui {
inline QPixmap asset(const QString &name)
{
    QPixmap image;
    const auto path = ":/assets/" + name;
    if (!QPixmapCache::find(path, &image)) {
        image.load(path);
        QPixmapCache::insert(path, image);
    }
    return image;
}

inline QPixmap symbol(const QString &name, const QColor &color = {})
{
    auto pixmap = asset(name + ".png");
    if (color.isValid()) {
        QPainter painter(&pixmap);
        painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
        painter.fillRect(pixmap.rect(), color);
    }
    return pixmap;
}

inline QFont type(int pixels, QFont::Weight weight = QFont::Normal)
{
    QFont font("Microsoft YaHei UI");
    font.setPixelSize(pixels);
    font.setWeight(weight);
    return font;
}

inline QPixmap logo()
{
    QPixmap pixmap(128, 128);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing);
    QLinearGradient gradient(0, 0, 125, 120);
    gradient.setColorAt(0, QColor("#70ffcc"));
    gradient.setColorAt(1, QColor("#18b7b6"));
    p.setPen(Qt::NoPen);
    p.setBrush(gradient);
    p.drawRoundedRect(pixmap.rect(), 38, 38);
    p.setPen(QPen(QColor("#0a2632"), 5, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(43, 49, 33, 32);
    p.drawLine(85, 49, 95, 32);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#0a2632"));
    p.drawChord(QRectF(18, 43, 92, 86), 0, 180 * 16);
    p.setBrush(QColor("#72ffdb"));
    for (int x : {45, 83}) p.drawEllipse(QPoint(x, 69), 5, 5);
    return pixmap;
}

class CategoryBox : public QComboBox {
protected:
    void paintEvent(QPaintEvent *event) override
    {
        QComboBox::paintEvent(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(QColor("#b6c6df"), 1.6, Qt::SolidLine, Qt::RoundCap));
        const QPoint center(width() - 17, height() / 2);
        painter.drawLine(center + QPoint(-4, -2), center + QPoint(0, 2));
        painter.drawLine(center + QPoint(0, 2), center + QPoint(4, -2));
    }
};


inline void drawCover(QPainter &p, const QRect &target, const QPixmap &photo, qreal zoom = 1.0)
{
    if (photo.isNull() || target.isEmpty()) return;
    const qreal ratio = qMin(qreal(photo.width()) / target.width(), qreal(photo.height()) / target.height()) / zoom;
    QRectF source(QPointF(), QSizeF(target.size()) * ratio);
    source.moveCenter(QRectF(photo.rect()).center());
    p.drawPixmap(target, photo, source);
}

inline void twoLines(QPainter &p, const QRect &box, const QString &text, int lineHeight)
{
    QTextLayout layout(text, p.font());
    QTextOption option;
    option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    layout.setTextOption(option);
    layout.beginLayout();
    auto first = layout.createLine();
    if (first.isValid()) first.setLineWidth(box.width());
    layout.endLayout();
    if (!first.isValid()) return;
    p.drawText(box.left(), box.top() + p.fontMetrics().ascent(), text.left(first.textLength()));
    const auto rest = text.mid(first.textLength()).trimmed();
    p.drawText(box.left(), box.top() + p.fontMetrics().ascent() + lineHeight,
               p.fontMetrics().elidedText(rest, Qt::ElideRight, box.width()));
}

class Spotlight : public QAbstractButton {
public:
    std::function<void(int)> selectSlide;

    Spotlight()
    {
        setFocusPolicy(Qt::StrongFocus);
        setCursor(Qt::PointingHandCursor);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setFixedHeight(210);
        fade.setDuration(460);
        fade.setEasingCurve(QEasingCurve::OutCubic);
        fade.setStartValue(0.);
        fade.setEndValue(1.);
        connect(&fade, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
            progress = v.toDouble();
            update();
        });
    }

    void display(const QString &label, int index, int count)
    {
        if (!text().isEmpty() && text() != label && isVisible()) {
            previous = current;
            fade.stop();
            fade.start();
        }
        current = index;
        total = count;
        setText(label);
        setAccessibleName(label);
        update();
    }

protected:
    QRect control(int direction) const {
        return QRect(width() - (direction < 0 ? 102 : 58), height() - 57, 36, 36);
    }

    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() == Qt::LeftButton && total > 1 && selectSlide) {
            for (int step : {-1, 1}) {
                if (control(step).contains(e->pos())) {
                    selectSlide((current + step + total) % total);
                    return;
                }
            }
            for (int i = 0; i < total; ++i) {
                if (QRect(158 + i * 24, height() - 53, 24, 30).contains(e->pos())) {
                    selectSlide(i);
                    return;
                }
            }
        }
        QAbstractButton::mousePressEvent(e);
    }

    void keyPressEvent(QKeyEvent *e) override
    {
        if (total && selectSlide && (e->key() == Qt::Key_Left || e->key() == Qt::Key_Right)) {
            selectSlide((current + total + (e->key() == Qt::Key_Left ? -1 : 1)) % total);
            return;
        }
        QAbstractButton::keyPressEvent(e);
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        QPainterPath clip;
        clip.addRoundedRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5), 19, 19);
        p.setClipPath(clip);
        const QStringList art = {"skyline.jpg", "sunset.jpg", "forest.jpg"};
        auto draw = [&](int slide, qreal zoom) {
            const auto image = asset(art[slide % art.size()]);
            const int span = qMin(width(), qRound(height() * 5.1));
            p.fillRect(rect(), QColor("#060e29"));
            drawCover(p, QRect(width() - span, 0, span, height()), image, zoom);
        };
        if (progress < 1) draw(previous, 1.0);
        p.setOpacity(progress);
        draw(current, 1 + .06 * (1 - progress));
        p.setOpacity(1);
        QLinearGradient shade(0, 0, width() * .71, 0);
        shade.setColorAt(0, QColor(5, 13, 36, 225));
        shade.setColorAt(.55, QColor(6, 13, 37, 148));
        shade.setColorAt(1, QColor(6, 13, 37, 0));
        p.fillRect(rect(), shade);
        p.setPen(QColor("#78ffdd"));
        p.setFont(type(13, QFont::DemiBold));
        p.drawPixmap(QRect(30, 25, 17, 17), symbol("spark-on", QColor("#70fada")));
        p.drawText(55, 39, "推荐阅读");
        const int space = width() * .6;
        int size = width() > 750 ? 27 : 21;
        while (size > 17 && QFontMetrics(type(size, QFont::Bold)).horizontalAdvance(text()) > space * 1.8) --size;
        const bool multiline = QFontMetrics(type(size, QFont::Bold)).horizontalAdvance(text()) > space;
        p.setFont(type(size, QFont::Bold));
        p.setOpacity(.35 + .65 * progress);
        p.setPen(Qt::white);
        twoLines(p, QRect(29, (height()-16)/2 - (multiline ? size : size/2) + int((1-progress)*12),
                          space, 78), text(), size + 7);
        p.setOpacity(1);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(underMouse() ? "#9affe3" : "#67f2ce"));
        p.drawRoundedRect(30, height()-57, 112, 36, 10, 10);
        p.setPen(QColor("#072330"));
        p.setFont(type(14, QFont::DemiBold));
        p.drawText(48, height()-34, "查看详情");
        p.drawPixmap(QRect(111, height()-46, 15, 15), symbol("next", QColor("#072330")));
        if (total > 1) {
            p.setPen(Qt::NoPen);
            for (int i = 0; i < total; ++i) {
                const int len = i == current ? 19 : 6;
                p.setBrush(i == current ? QColor("#6bf8d3") : QColor("#8797b0"));
                p.drawRoundedRect(170 + i*24 - len/2, height()-42, len, 6, 3, 3);
            }
            for (int step : {-1, 1}) {
                const QRect button = control(step);
                p.setBrush(QColor(9, 18, 44, 175));
                p.setPen(QColor(255,255,255,80));
                p.drawEllipse(button);
                p.save();
                p.translate(button.center() + QPoint(1, 1));
                p.scale(step, 1);
                p.drawPixmap(QRect(-9, -9, 18, 18), symbol("next", Qt::white));
                p.restore();
            }
        }
        p.setBrush(Qt::NoBrush);
        p.setPen(hasFocus() ? QColor("#64edcd") : QColor(165, 219, 255, 65));
        p.drawPath(clip);
    }

private:
    QVariantAnimation fade;
    qreal progress = 1;
    int current = 0;
    int previous = 0;
    int total = 0;
};

inline QString cover(const QString &title)
{
    const QString lower = title.toLower();
    if (lower.contains("compose")) return "compose";
    if (lower.contains("flutter") || lower.contains("dart")) return "flutter";
    if (lower.contains("kotlin") || lower.contains("协程")) return "kotlin";
    if (lower.contains("架构") || lower.contains("mvvm") || lower.contains("mvi") ||
        lower.contains("gradle") || lower.contains("设计模式")) return "arch";
    if (lower.contains(QRegularExpression("\\bai\\b|agent|模型|智能|claude|gpt|codex|llm"))) return "ai";
    return "android";
}

inline QString artwork(const QModelIndex &index)
{
    const auto tech = index.data(Qt::UserRole + 3).toString();
    const int row = index.row();
    if (tech == "arch") return row % 2 ? "nodes" : "silicon";
    if (row % 3 == 1 && tech == "compose") return "nodes";
    if (row % 3 == 2 && tech == "compose") return "keys";
    if (row % 3 == 2 && tech == "flutter") return "keys";
    if (tech == "kotlin") return row % 3 == 0 ? "kotlin" : "prism";
    if (tech == "ai") return row % 2 ? "ai" : "robot";
    if (tech == "android") {
        static const QStringList covers = {"keys", "droid", "nodes", "silicon", "droid", "keys"};
        return covers.at(row % covers.size());
    }
    return tech;
}

class ArticleDelegate : public QStyledItemDelegate {
public:
    explicit ArticleDelegate(QListWidget *view) : QStyledItemDelegate(view)
    {
        lift.setDuration(190);
        lift.setStartValue(0.);
        lift.setEndValue(1.);
        lift.setEasingCurve(QEasingCurve::OutCubic);
        connect(&lift, &QVariantAnimation::valueChanged, view, [this, view](const QVariant &value) {
            amount = value.toDouble();
            view->viewport()->update();
        });
    }

    void hover(int row)
    {
        if (row == hovered) return;
        hovered = row;
        lift.stop();
        lift.start();
    }

    bool favorites = false;
    bool compact = false;
    QSize cell;

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override
    {
        return cell;
    }

    QRect bookmark(QRect rect) const
    {
        if (compact) return QRect(rect.right() - 84, rect.center().y() - 18, 36, 36);
        return QRect(rect.right() - 52, rect.top() + 17, 32, 32);
    }

    QRect external(QRect rect) const
    {
        if (compact) return QRect(rect.right() - 45, rect.center().y() - 18, 36, 36);
        return QRect(rect.right() - 50, rect.bottom() - 48, 32, 32);
    }

    void paint(QPainter *p, const QStyleOptionViewItem &opt, const QModelIndex &index) const override
    {
        const auto rect = opt.rect;
        const auto article = index.data(Qt::UserRole).toJsonObject();
        const bool selected = opt.state & QStyle::State_Selected;
        const bool over = opt.state & QStyle::State_MouseOver;
        const qreal motion = index.row() == hovered && over ? amount : 0;
        const auto title = index.data().toString();
        const auto category = index.data(Qt::UserRole + 2).toString();
        const auto meta = index.data(Qt::UserRole + 1).toString();
        const auto cover = artwork(index);
        const int rise = qRound(motion * 4);
        const auto surface = rect.adjusted(7, 7, -7, -8).translated(0, -rise);
        QPainterPath path;
        path.addRoundedRect(surface, 15, 15);
        p->save();
        p->setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        p->setPen(Qt::NoPen);
        if (motion > 0) {
            for (int i = 1; i < 6; ++i) {
                p->setBrush(QColor(63, 244, 201, int(6 * motion)));
                p->drawRoundedRect(surface.adjusted(-i, -i, i, i), 15+i, 15+i);
            }
        }
        p->setClipPath(path, Qt::IntersectClip);
        p->fillRect(surface, QColor(selected ? "#1b3440" : over ? "#1a2940" : "#151f32"));
        const int left = surface.x()+16;
        const int base = surface.bottom()-32;
        if (!compact) {
            const auto photo = surface.adjusted(0, 0, 0, -106);
            drawCover(*p, photo, asset(cover+".jpg"), 1. + .055 * motion);
            QLinearGradient fade(0, photo.top(), 0, photo.bottom());
            fade.setColorAt(.45, Qt::transparent);
            fade.setColorAt(1, QColor(6, 12, 24, 150));
            p->fillRect(photo, fade);
            p->setFont(type(15, QFont::DemiBold));
            p->setPen(QColor("#f0f4ff"));
            twoLines(*p, QRect(left, photo.bottom()+12, surface.width()-32, 47), title, 22);
        } else {
            p->setPen(QColor("#eff4ff"));
            p->setFont(type(15, QFont::DemiBold));
            p->drawText(left, surface.top()+26, p->fontMetrics().elidedText(title, Qt::ElideRight, surface.width()-120));
        }

        static const QHash<QString, QColor> accents = {
            {"silicon", "#ffc37a"}, {"prism", "#e8adff"}, {"nodes", "#9ccfff"},
            {"keys", "#ffacd6"}, {"robot", "#8adaff"}, {"droid", "#89f0b3"}
        };
        const auto color = accents.value(cover, "#79fae4");
        int metaLeft = left;
        if (!category.isEmpty()) {
            p->setFont(type(12, QFont::DemiBold));
            const auto shortLabel = p->fontMetrics().elidedText(category, Qt::ElideRight, 110);
            QRect tag(left-2, compact ? base-2 : surface.bottom()-139,
                      p->fontMetrics().horizontalAdvance(shortLabel)+19, 23);
            p->setBrush(QColor(8,16,34,222));
            p->setPen(Qt::NoPen);
            p->drawRoundedRect(tag, 7, 7);
            p->setPen(color);
            p->drawText(tag, Qt::AlignCenter, shortLabel);
            if (compact) metaLeft = tag.right()+12;
        }
        p->setFont(type(12));
        p->setPen(QColor("#a0aec7"));
        const int metaWidth = (compact ? bookmark(rect) : external(rect)).left()-metaLeft-3;
        p->drawText(metaLeft, base+13, p->fontMetrics().elidedText(meta, Qt::ElideRight, metaWidth));

        if (article.value("id").toInteger() > 0) {
            const bool saved = favorites || article.value("collect").toBool();
            auto button = bookmark(rect).translated(0, -rise);
            p->setPen(Qt::NoPen);
            p->setBrush(QColor(9, 17, 34, 200));
            p->drawRoundedRect(button, 10, 10);
            p->drawPixmap(button.adjusted(7,7,-7,-7), symbol(saved ? "saved-on" : "saved",
                          QColor(saved ? "#69f5ce" : "#e0e8f8")));
        }
        if (!article.value("link").toString().isEmpty()) {
            p->setPen(QPen(QColor(over ? "#65f1cd" : "#a4b5d1"), 1.7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            const auto c = external(rect).center() + QPoint(1, -rise);
            p->drawLine(c + QPoint(-5,5), c + QPoint(5,-5));
            p->drawLine(c + QPoint(-4,-5), c + QPoint(5,-5));
            p->drawLine(c + QPoint(5,-5), c + QPoint(5,4));
        }
        p->setClipping(false);
        p->setPen(QPen(QColor(over || selected ? "#53d3bb" : "#26334b"), 1));
        p->setBrush(Qt::NoBrush);
        p->drawPath(path);
        p->restore();
    }
private:
    QVariantAnimation lift;
    int hovered = -1;
    qreal amount = 0;
};

class FeedList : public QListWidget {
public:
    FeedList()
    {
        scroll.setTargetObject(verticalScrollBar());
        scroll.setPropertyName("value");
        scroll.setDuration(180);
        scroll.setEasingCurve(QEasingCurve::OutCubic);
        connect(verticalScrollBar(), &QScrollBar::sliderPressed, &scroll, &QPropertyAnimation::stop);
        setViewMode(QListView::IconMode);
        setMovement(QListView::Static);
        setResizeMode(QListView::Adjust);
        setWrapping(true);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
        setSpacing(0);
        setFrameShape(QFrame::NoFrame);
        setStyleSheet("background:transparent;");
    }
    void arrange()
    {
        const int width = viewport()->width();
        if (!cards || width < 50) return;
        int count = cards->compact ? 1 : qBound(1, width / 250, 5);
        int span = (width - 3) / count;
        const int h = cards->compact ? 90 : 121 + qBound(108, (span-14)*4/9, 182);
        cards->cell = QSize(span,h);
        setGridSize(cards->cell);
        doItemsLayout();
        viewport()->update();
    }

    ArticleDelegate *cards = nullptr;
protected:
    void wheelEvent(QWheelEvent *event) override
    {
        auto *bar = verticalScrollBar();
        const int delta = event->angleDelta().y();
        if (event->pixelDelta().y() || !delta || !bar->maximum()) {
            scroll.stop();
            QListWidget::wheelEvent(event);
            return;
        }
        const int oldTarget = scroll.endValue().toInt();
        const bool continuing = scroll.state() == QAbstractAnimation::Running &&
                                (oldTarget - bar->value()) * delta < 0;
        const int position = continuing ? oldTarget : bar->value();
        const int distance = qRound((cards->compact ? 110 : 156) * delta / 120.0);
        scroll.stop();
        scroll.setStartValue(bar->value());
        scroll.setEndValue(qBound(0, position - distance, bar->maximum()));
        scroll.start();
        event->accept();
    }
    void resizeEvent(QResizeEvent *event) override
    {
        QListWidget::resizeEvent(event);
        arrange();
    }
private:
    QPropertyAnimation scroll;
};

}
