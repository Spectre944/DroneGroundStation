#ifndef MINISPECTRUM_H
#define MINISPECTRUM_H

/**
    @file  minispectrum.h
    @brief Мини-спектр для карточки БДБГ — контур идущего (последнего) спектра без осей и подписей.
    @note  Только линия без заливки: видно форму спектра и что набор идёт (контур растёт).
           Каналы и параметры не показываются — они в полном окне спектра.
           Шкала Y — log(1 + импульсы), нормирована по максимуму: видны и фон, и пики.
           1024 канала сводятся к ширине виджета: в пикселе — максимум каналов.
           Щелчок — clicked(): страница «Прилади» показывает / скрывает полное окно спектра;
           подсказка «▾ спектр» / «▴ сховати», рамка подсвечивается (как PaedTrend).
*/

#include <QVector>
#include <QWidget>

#include "backend/classes/core_types.h"

class MiniSpectrum : public QWidget
{
    Q_OBJECT
public:
    explicit MiniSpectrum(QWidget *parent = nullptr);

    void setSpectrum(const Spectrum &s);    ///< spectrumUpdated / spectrumFinished
    void clear();
    void setExpanded(bool on);              ///< полное окно открыто — «▴»

    QSize sizeHint() const override { return QSize(220, 120); }
    QSize minimumSizeHint() const override { return QSize(120, 50); }

signals:
    void clicked();

protected:
    void paintEvent(QPaintEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void enterEvent(QEnterEvent *e) override;
    void leaveEvent(QEvent *e) override;

private:
    QVector<quint16> m_channels;
    bool m_collecting = false;              ///< идёт набор — точка-индикатор
    bool m_expanded = false;
    bool m_hover = false;
};

#endif // MINISPECTRUM_H
