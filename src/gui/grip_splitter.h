#pragma once

#include <QSplitter>
#include <QSplitterHandle>

class QEnterEvent;
class QEvent;
class QMouseEvent;
class QPaintEvent;

// The bar between two parts of a GripSplitter: a clearly visible gray bar with a row of grip
// dots in the middle, that turns blue while the mouse is over it or drags it. The plain Qt bar
// is drawn almost in the background color, so it is hard to find.
class GripHandle : public QSplitterHandle
{
  public:
    GripHandle(Qt::Orientation orientation, QSplitter *parent);

  protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

  private:
    bool hovered{false};
    bool dragging{false};
};

// A QSplitter whose bars are GripHandle: drag them to resize the parts.
class GripSplitter : public QSplitter
{
  public:
    static constexpr int handle_width = 8;

    explicit GripSplitter(Qt::Orientation orientation, QWidget *parent = nullptr);

  protected:
    QSplitterHandle *createHandle() override;
};
