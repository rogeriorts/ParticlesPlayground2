#include <gui/grip_splitter.h>

#include <QColor>
#include <QEnterEvent>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPointF>

namespace
{
const QColor bar_color(185, 191, 200);   // light gray, darker than the window background
const QColor active_color(61, 127, 217); // blue: under the mouse or being dragged
const QColor dot_color(107, 114, 128);   // dark gray grip dots
const QColor active_dot_color(255, 255, 255);
constexpr int dot_count = 5;
constexpr double dot_radius = 1.5;
constexpr double dot_spacing = 6.0;
} // namespace

GripHandle::GripHandle(Qt::Orientation orientation, QSplitter *parent)
    : QSplitterHandle(orientation, parent)
{
    setAttribute(Qt::WA_Hover);
    setToolTip(tr("Drag to resize"));
}

void GripHandle::paintEvent(QPaintEvent * /*event*/)
{
    const bool active = hovered || dragging;
    QPainter painter(this);
    painter.fillRect(rect(), active ? active_color : bar_color);

    // A row of dots in the middle, along the bar
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(active ? active_dot_color : dot_color);
    const QPointF center = QRectF(rect()).center();
    for (int i = 0; i < dot_count; ++i)
    {
        // dots centered on the middle: -2, -1, 0, 1, 2 spacings for 5 dots
        const double offset = (i - ((dot_count - 1) / 2.0)) * dot_spacing;
        const QPointF dot = orientation() == Qt::Horizontal ? center + QPointF(0.0, offset)
                                                            : center + QPointF(offset, 0.0);
        painter.drawEllipse(dot, dot_radius, dot_radius);
    }
}

void GripHandle::enterEvent(QEnterEvent *event)
{
    hovered = true;
    update();
    QSplitterHandle::enterEvent(event);
}

void GripHandle::leaveEvent(QEvent *event)
{
    hovered = false;
    update();
    QSplitterHandle::leaveEvent(event);
}

void GripHandle::mousePressEvent(QMouseEvent *event)
{
    dragging = event->button() == Qt::LeftButton;
    update();
    QSplitterHandle::mousePressEvent(event);
}

void GripHandle::mouseReleaseEvent(QMouseEvent *event)
{
    dragging = false;
    update();
    QSplitterHandle::mouseReleaseEvent(event);
}

GripSplitter::GripSplitter(Qt::Orientation orientation, QWidget *parent)
    : QSplitter(orientation, parent)
{
    setHandleWidth(handle_width);
    setChildrenCollapsible(false); // a part can be made small, never disappear
}

QSplitterHandle *GripSplitter::createHandle()
{
    return new GripHandle(orientation(), this);
}
