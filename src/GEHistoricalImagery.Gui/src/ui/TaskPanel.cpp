#include "TaskPanel.h"

#include "DateList.h"
#include "Theme.h"
#include "Widgets.h"

#include <QBoxLayout>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QLabel>
#include <QLocale>
#include <QPlainTextEdit>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QUrl>

static void showInFolder(const QString &path)
{
#if defined(Q_OS_WIN)
	QProcess::startDetached(QStringLiteral("explorer.exe"), {QStringLiteral("/select,"), QDir::toNativeSeparators(path)});
#elif defined(Q_OS_MACOS)
	QProcess::startDetached(QStringLiteral("open"), {QStringLiteral("-R"), path});
#else
	const QFileInfo info(path);
	QDesktopServices::openUrl(QUrl::fromLocalFile(info.isDir() ? path : info.absolutePath()));
#endif
}

static QString describeStage(const QString &stage)
{
	if (stage == QLatin1String("DownloadingTiles"))
		return TaskRow::tr("Downloading tiles");
	if (stage == QLatin1String("SavingImage"))
		return TaskRow::tr("Saving image");
	return TaskRow::tr("Preparing");
}

TaskRow::TaskRow(Job *job, QWidget *parent)
	: QFrame(parent)
	, m_job(job)
	, m_icon(new QLabel(this))
	, m_title(new ElidedLabel(Qt::ElideMiddle, this))
	, m_status(new ElidedLabel(Qt::ElideRight, this))
	, m_progress(new QProgressBar(this))
	, m_showOnMap(createToolButton(QStringLiteral("fit"), tr("Show on map"), this))
	, m_openFolder(createToolButton(QStringLiteral("folder"), tr("Show in folder"), this))
	, m_log(createToolButton(QStringLiteral("log"), tr("Show messages"), this))
	, m_retry(createToolButton(QStringLiteral("retry"), tr("Try again"), this))
	, m_cancel(createToolButton(QStringLiteral("close"), tr("Cancel"), this))
	, m_remove(createToolButton(QStringLiteral("close"), tr("Remove from list, but keep the file"), this))
{
	m_title->setFullText(QDir::fromNativeSeparators(job->request().output).section(QLatin1Char('/'), -1));
	m_progress->setTextVisible(false);
	m_progress->setFixedHeight(6);
	m_progress->setRange(0, 1000);
	setRole(m_status, "secondary");

	auto *text = new QVBoxLayout;
	text->setSpacing(2);
	text->addWidget(m_title);
	text->addWidget(m_progress);
	text->addWidget(m_status);

	auto *layout = new QHBoxLayout(this);
	layout->setContentsMargins(12, 6, 8, 6);
	layout->addWidget(m_icon);
	layout->addSpacing(4);
	layout->addLayout(text, 1);
	for (QToolButton *button : {m_showOnMap, m_openFolder, m_log, m_retry, m_cancel, m_remove})
		layout->addWidget(button);

	connect(m_showOnMap, &QToolButton::clicked, this, [this] { emit showOnMapRequested(m_job); });
	connect(m_openFolder, &QToolButton::clicked, this, [this] { showInFolder(m_job->request().output); });
	connect(m_log, &QToolButton::clicked, this, &TaskRow::showLog);
	connect(m_retry, &QToolButton::clicked, this, [this] { emit retryRequested(m_job); });
	connect(m_cancel, &QToolButton::clicked, m_job, &Job::cancel);
	connect(m_remove, &QToolButton::clicked, this, [this] { emit removeRequested(m_job); });
	connect(m_job, &Job::changed, this, &TaskRow::updateState);
	updateState();
}

void TaskRow::updateState()
{
	using State = Job::State;
	const State state = m_job->state();
	const bool running = state == State::Running;

	QString icon = QStringLiteral("clock"), status;
	const char *role = "secondary";
	switch (state)
	{
	case State::Queued:
		status = tr("Waiting");
		break;
	case State::Running:
	{
		icon = QStringLiteral("save");
		status = describeStage(m_job->stage()) + QStringLiteral("  ·  ") + QLocale().toString(m_job->progress() * 100, 'f', 0) + QLatin1Char('%');
		if (const int remaining = m_job->remainingSeconds(); remaining >= 0)
			status += QStringLiteral("  ·  ") + tr("%1 left").arg(formatDuration(remaining));
		break;
	}
	case State::Succeeded:
	{
		icon = QStringLiteral("check");
		const int missing = m_job->tilesTotal() - m_job->tilesDownloaded();
		QStringList parts;
		if (missing > 0)
		{
			icon = QStringLiteral("warning");
			role = "warning";
			parts += tr("%1 of %2 tiles have no imagery").arg(missing).arg(m_job->tilesTotal());
		}
		else
		{
			parts += tr("Done, %n tiles", nullptr, m_job->tilesTotal());
		}

		//Tell which imagery was used, because it may not be what was asked for.
		QStringList dates;
		const auto &counts = m_job->dates();
		for (int i = 0; i < std::min(3, int(counts.size())); i++)
		{
			const QString date = counts[i].date.isValid() ? formatDate(counts[i].date) : tr("unknown date");
			dates += counts.size() == 1 ? date : QStringLiteral("%1 (%2%)").arg(date).arg(qRound(100.0 * counts[i].tiles / std::max(1, m_job->tilesDownloaded())));
		}
		if (counts.size() > 3)
			dates += tr("%n other dates", nullptr, int(counts.size()) - 3);
		if (!dates.isEmpty())
			parts += tr("Imagery from %1").arg(dates.join(QStringLiteral(", ")));
		status = parts.join(QStringLiteral("  ·  "));
		break;
	}
	case State::Empty:
		icon = QStringLiteral("warning");
		role = "warning";
		status = tr("There is no imagery that matches the selected date and options.");
		break;
	case State::Failed:
		icon = QStringLiteral("warning");
		role = "error";
		status = tr("Failed: %1").arg(m_job->error().simplified());
		break;
	case State::Cancelled:
		icon = QStringLiteral("close");
		status = tr("Cancelled");
		break;
	}

	m_icon->setPixmap(Theme::icon(icon).pixmap(18, 18));
	m_status->setFullText(status);
	setRole(m_status, role);
	m_progress->setVisible(running);
	m_progress->setValue(int(m_job->progress() * 1000));
	m_showOnMap->setVisible(state == State::Succeeded);
	m_openFolder->setVisible(state == State::Succeeded);
	m_log->setVisible(state != State::Queued);
	m_retry->setVisible(m_job->isFinished() && state != State::Succeeded);
	m_cancel->setVisible(!m_job->isFinished());
	m_remove->setVisible(m_job->isFinished());
}

void TaskRow::showLog()
{
	auto *dialog = new QDialog(window());
	dialog->setAttribute(Qt::WA_DeleteOnClose);
	dialog->setWindowTitle(tr("Messages – %1").arg(QFileInfo(m_job->request().output).fileName()));
	dialog->resize(720, 420);

	auto *text = new QPlainTextEdit(dialog);
	text->setReadOnly(true);
	text->setLineWrapMode(QPlainTextEdit::NoWrap);
	text->setPlainText(toShellCommand(QStringList{QStringLiteral("GEHistoricalImagery")} + m_job->request().toArguments()) + QStringLiteral("\n\n") + m_job->log().join(QLatin1Char('\n')));
	if (!m_job->error().isEmpty())
		text->appendPlainText(m_job->error());
	connect(m_job, &Job::messageLogged, text, &QPlainTextEdit::appendPlainText);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, dialog);
	connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
	auto *layout = new QVBoxLayout(dialog);
	layout->addWidget(text);
	layout->addWidget(buttons);
	dialog->show();
}

TaskPanel::TaskPanel(JobQueue *queue, QWidget *parent)
	: QWidget(parent)
	, m_queue(queue)
	, m_header(createLabel({}, "heading", this))
	, m_clear(nullptr)
{
	auto *clear = createLinkButton(tr("Clear finished"), this);
	m_clear = clear;
	auto *close = createToolButton(QStringLiteral("chevron-down"), tr("Hide exports"), this);
	m_header->setWordWrap(false);

	auto *header = new QHBoxLayout;
	header->setContentsMargins(12, 2, 8, 2);
	header->addWidget(m_header, 1);
	header->addWidget(clear);
	header->addWidget(close);

	auto *content = new QWidget(this);
	m_rows = new QVBoxLayout(content);
	m_rows->setContentsMargins(0, 0, 0, 0);
	m_rows->setSpacing(0);
	m_rows->addStretch(1);
	auto *scroll = new QScrollArea(this);
	scroll->setWidget(content);
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	layout->addLayout(header);
	layout->addWidget(createSeparator(this));
	layout->addWidget(scroll, 1);
	setMinimumHeight(110);

	connect(clear, &QPushButton::clicked, queue, &JobQueue::removeFinished);
	connect(close, &QToolButton::clicked, this, &TaskPanel::closeRequested);
	connect(queue, &JobQueue::jobAdded, this, [this](Job *job) {
		auto *row = new TaskRow(job, this);
		m_rowByJob.insert(job, row);
		//Newest first
		m_rows->insertWidget(0, row);
		connect(row, &TaskRow::retryRequested, m_queue, &JobQueue::retry);
		connect(row, &TaskRow::removeRequested, m_queue, &JobQueue::remove, Qt::QueuedConnection);
		connect(row, &TaskRow::showOnMapRequested, this, &TaskPanel::showOnMapRequested);
		connect(job, &Job::changed, this, &TaskPanel::updateHeader);
		updateHeader();
	});
	connect(queue, &JobQueue::jobRemoved, this, [this](Job *job) {
		if (TaskRow *row = m_rowByJob.take(job))
		{
			row->hide();
			row->deleteLater();
		}
		updateHeader();
	});
	updateHeader();
}

void TaskPanel::updateHeader()
{
	const int active = m_queue->activeCount();
	m_header->setText(active > 0 ? tr("Exports (%n remaining)", nullptr, active) : tr("Exports"));
	m_clear->setVisible(active < m_queue->jobs().size());
}
