#ifndef CARDHEADER_H
#define CARDHEADER_H

/**
    @file  cardheader.h
    @brief Шапка карточки на странице «Прилади»: значок, название, состояние, кнопка меню, линия снизу.
    @note  Одинаковая у карточек «Спектр» и «Графіки польоту» (БДБГ и «Дані розвідки» —
           со своими формами, по тому же образцу):
             значок 20 px · название (md, жирное) · состояние (sm, серое; место — по stretch) ·
             кнопка «⋮» с меню (если задано setMenu) · тонкая линия под шапкой.
           Меню — вместо ряда кнопок и галочек: вид, шкала, сравнение, «Скинути», «Очистити».
*/

#include <QWidget>

class QLabel;
class QMenu;
class QToolButton;

class CardHeader : public QWidget
{
    Q_OBJECT
public:
    explicit CardHeader(const QString &title, const QString &svgIcon, QWidget *parent = nullptr);

    QLabel *title() const { return m_title; }
    QLabel *state() const { return m_state; }
    void setMenu(QMenu *menu);              ///< кнопка «⋮» справа

protected:
    void changeEvent(QEvent *e) override;

private:
    void updateIcons();

    QString      m_svg;
    QLabel      *m_icon = nullptr;
    QLabel      *m_title = nullptr;
    QLabel      *m_state = nullptr;
    QToolButton *m_menuButton = nullptr;
};

#endif // CARDHEADER_H
