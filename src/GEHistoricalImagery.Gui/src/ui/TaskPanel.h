#pragma once

#include "core/JobQueue.h"

#include <QFrame>
#include <QHash>

class ElidedLabel;
class QLabel;
class QProgressBar;
class QToolButton;
class QVBoxLayout;

/// One export in the list
class TaskRow : public QFrame
{
	Q_OBJECT

public:
	TaskRow(Job *job, QWidget *parent);

signals:
	void retryRequested(Job *job);
	void removeRequested(Job *job);
	/// Show the exported region and date on the map
	void showOnMapRequested(Job *job);

private:
	void updateState();
	void showLog();

	Job *m_job;
	QLabel *m_icon;
	ElidedLabel *m_title;
	ElidedLabel *m_status;
	QProgressBar *m_progress;
	QToolButton *m_showOnMap;
	QToolButton *m_openFolder;
	QToolButton *m_log;
	QToolButton *m_retry;
	QToolButton *m_cancel;
	QToolButton *m_remove;
};

/// The list of running and finished exports
class TaskPanel : public QWidget
{
	Q_OBJECT

public:
	explicit TaskPanel(JobQueue *queue, QWidget *parent = nullptr);

signals:
	void showOnMapRequested(Job *job);
	void closeRequested();

private:
	void updateHeader();

	JobQueue *m_queue;
	QLabel *m_header;
	QWidget *m_clear;
	QVBoxLayout *m_rows;
	QHash<Job *, TaskRow *> m_rowByJob;
};
