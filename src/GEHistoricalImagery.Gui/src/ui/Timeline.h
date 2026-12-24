#pragma once

#include "core/Session.h"

#include <QWidget>

/// All dates on a time axis. Click or use the arrow keys to choose the previewed date.
class Timeline : public QWidget
{
	Q_OBJECT

public:
	explicit Timeline(Session *session, QWidget *parent = nullptr);

	QSize sizeHint() const override { return {600, 58}; }

protected:
	bool event(QEvent *event) override;
	void paintEvent(QPaintEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void leaveEvent(QEvent *event) override;
	void keyPressEvent(QKeyEvent *event) override;

private:
	double dateToX(QDate date) const;
	int entryAt(double x) const;
	void updateRange();

	Session *m_session;
	QDate m_first;
	QDate m_last;
	int m_hovered = -1;
};
