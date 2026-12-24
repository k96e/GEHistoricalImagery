#pragma once

#include "core/Session.h"

#include <QWidget>

class DateFilterModel;
class QCheckBox;
class QComboBox;
class QLabel;
class QListView;
class QProgressBar;
class QPushButton;
class QToolButton;

/// Choose dates to preview and export
class DatesPanel : public QWidget
{
	Q_OBJECT

public:
	explicit DatesPanel(Session *session, QWidget *parent = nullptr);

signals:
	void compareRequested(int index);
	void saveAvailabilityRequested();

private:
	void updateDates();
	void updateState();
	void updateCurrent();
	void updateSelection();
	void showContextMenu(QPoint position);

	Session *m_session;
	DateFilterModel *m_filter;
	QLabel *m_summary;
	QToolButton *m_menuButton;
	QCheckBox *m_completeOnly;
	QComboBox *m_year;
	QListView *m_list;
	QLabel *m_placeholder;
	QProgressBar *m_progress;
	QLabel *m_progressText;
	QPushButton *m_query;
	QPushButton *m_cancel;
	QLabel *m_hint;
	QWidget *m_progressRow;
	QLabel *m_checkedCount;
	QPushButton *m_checkAll;
	QPushButton *m_uncheckAll;
	bool m_updating = false;
};
