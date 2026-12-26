#pragma once
#include <QComboBox>
#include <QPainter>
#include <QPushButton>
#include <QWidget>

namespace Composer {
class Surface final : public QWidget {
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        auto edge = palette().text().color();
        edge.setAlpha(32);
        p.setPen(edge);
        p.setBrush(palette().base());
        p.drawRoundedRect(QRectF(rect()).adjusted(1,1,-1,-1), 26, 26);
    }
};

class Icon final : public QPushButton {
public:
    enum Kind { Plus, Send };
    explicit Icon(Kind kind) : kind(kind)
    {
        setFixedSize(34,34);
        setCursor(Qt::PointingHandCursor);
    }
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QPointF c = QRectF(rect()).center();
        auto color = palette().text().color();
        if (kind == Send || underMouse() || isDown()) {
            auto fill = color;
            if (kind == Plus) fill.setAlpha(isDown() ? 42 : 18);
            else {
                fill = isEnabled() ? palette().highlight().color() : color;
                if (!isEnabled()) fill.setAlpha(56);
                else if (isDown()) fill = fill.darker(120);
                color = palette().highlightedText().color();
            }
            p.setPen(Qt::NoPen);
            p.setBrush(fill);
            p.drawEllipse(c,16,16);
        }
        if (hasFocus()) {
            p.setPen(QPen(palette().highlight(), 1.5));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(c,16,16);
        }
        p.translate(c);
        p.setPen(QPen(color, 1.9, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        if (kind == Plus) {
            p.drawLine(-6,0,6,0);
            p.drawLine(0,-6,0,6);
        } else if (property("busy").toBool()) {
            p.fillRect(-5,-5,10,10,color);
        } else {
            p.drawLine(0,6,0,-6);
            p.drawLine(-5,-1,0,-6);
            p.drawLine(5,-1,0,-6);
        }
    }
private:
    Kind kind;
};

class Picker final : public QComboBox {
public:
    explicit Picker(bool center = false) : centered(center)
    {
        setCursor(Qt::PointingHandCursor);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        setMinimumHeight(fontMetrics().height() + 12);
    }
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        auto color = palette().text().color();
        if (centered) color.setAlpha(165);
        if (hasFocus() || underMouse()) {
            auto fill = color;
            fill.setAlpha(16);
            p.setPen(Qt::NoPen);
            p.setBrush(fill);
            p.drawRoundedRect(rect(),12,12);
        }
        const auto title = fontMetrics().elidedText(currentText(),Qt::ElideRight,qMax(0,width()-30));
        const int length = fontMetrics().horizontalAdvance(title);
        const int x = centered ? (width()-length-20)/2 : 4;
        p.setPen(color);
        p.drawText(QRect(x,0,length+2,height()), Qt::AlignVCenter | Qt::AlignLeft, title);
        p.translate(x+length+11, height()/2);
        p.setPen(QPen(color,1.5,Qt::SolidLine,Qt::RoundCap));
        p.drawLine(-4,-2,0,2);
        p.drawLine(0,2,4,-2);
    }
private:
    bool centered;
};
}
