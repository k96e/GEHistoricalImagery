#include "DatesPanel.h"

#include "DateList.h"
#include "Theme.h"
#include "Widgets.h"

#include <QBoxLayout>
#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QListView>
#include <QLocale>
#include <QMenu>
#include <QProgressBar>
#include <QPushButton>
#include <algorithm>

static QString describeStage(const QString &stage)
{
	if (stage == QLatin1String("QueryingLayers"))
		return DatesPanel::tr("Checking releases for changes…");
	if (stage == QLatin1String("LoadingGeometry") || stage == QLatin1String("ProcessingGeometry"))
		return DatesPanel::tr("Loading covered areas…");
	return DatesPanel::tr("Looking for dates…");
}

DatesPanel::DatesPanel(Session *session, QWidget *parent)
	: QWidget(parent)
	, m_session(session)
	, m_filter(new DateFilterModel(this))
	, m_summary(createLabel({}, "secondary", this))
	, m_menuButton(createToolButton(QStringLiteral("more"), tr("More actions"), this))
	, m_completeOnly(new QCheckBox(tr("Full coverage only"), this))
	, m_year(new QComboBox(this))
	, m_list(new QListView(this))
	, m_placeholder(createLabel({}, "secondary", this))
	, m_progress(new QProgressBar(this))
	, m_progressText(createLabel({}, "secondary", this))
	, m_query(new QPushButton(this))
	, m_cancel(createLinkButton(tr("Cancel"), this))
	, m_hint(createLabel({}, "secondary", this))
	, m_progressRow(new QWidget(this))
	, m_checkedCount(createLabel({}, "secondary", this))
	, m_checkAll(createLinkButton(tr("Check all"), this))
	, m_uncheckAll(createLinkButton(tr("Uncheck all"), this))
{
	m_filter->setSourceModel(new DateListModel(session, this));
	m_list->setModel(m_filter);
	m_list->setItemDelegate(new DateDelegate(m_list));
	m_list->setUniformItemSizes(false);
	m_list->setMouseTracking(true);
	m_list->setMinimumHeight(140);
	m_list->setContextMenuPolicy(Qt::CustomContextMenu);
	m_list->setObjectName(QStringLiteral("dates"));
	m_completeOnly->setObjectName(QStringLiteral("completeOnly"));
	m_list->setAccessibleName(tr("Available dates"));
	m_placeholder->setAlignment(Qt::AlignCenter);
	m_placeholder->setMargin(16);
	m_summary->setWordWrap(false);
	m_summary->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
	m_progress->setTextVisible(false);
	m_progress->setFixedHeight(6);
	m_progress->setRange(0, 1000);
	m_year->setAccessibleName(tr("Year"));

	auto *menu = new QMenu(m_menuButton);
	QAction *refresh = menu->addAction(Theme::icon(QStringLiteral("retry")), tr("Query again"), session, &Session::queryDates);
	QAction *save = menu->addAction(Theme::icon(QStringLiteral("save")), tr("Save covered areas as GeoJSON…"), this, &DatesPanel::saveAvailabilityRequested);
	connect(menu, &QMenu::aboutToShow, this, [this, refresh, save] {
		const bool ready = m_session->datesState() == Session::DatesState::Ready;
		refresh->setEnabled(ready || m_session->datesState() == Session::DatesState::Empty);
		save->setEnabled(ready);
	});
	m_menuButton->setMenu(menu);
	m_menuButton->setPopupMode(QToolButton::InstantPopup);
	m_menuButton->setStyleSheet(QStringLiteral("QToolButton::menu-indicator { image: none; } QToolButton[popupMode=\"2\"] { padding-right: 5px; }"));

	auto *header = new QHBoxLayout;
	header->addWidget(createLabel(tr("Dates"), "heading", this));
	header->addWidget(m_summary, 1);
	header->addWidget(m_menuButton);

	auto *filters = new QHBoxLayout;
	filters->addWidget(m_completeOnly, 1);
	filters->addWidget(m_year);

	auto *progressHeader = new QHBoxLayout;
	progressHeader->addWidget(m_progressText, 1);
	progressHeader->addWidget(m_cancel);
	auto *progressLayout = new QVBoxLayout(m_progressRow);
	progressLayout->setContentsMargins(0, 0, 0, 0);
	progressLayout->setSpacing(2);
	progressLayout->addLayout(progressHeader);
	progressLayout->addWidget(m_progress);

	auto *checkRow = new QHBoxLayout;
	checkRow->addWidget(m_checkedCount, 1);
	checkRow->addWidget(m_checkAll);
	checkRow->addWidget(m_uncheckAll);

	auto *listLayout = new QVBoxLayout(m_list);
	listLayout->addWidget(m_placeholder);

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(6);
	layout->addLayout(header);
	layout->addLayout(filters);
	layout->addWidget(m_list, 1);
	layout->addWidget(m_progressRow);
	layout->addWidget(m_hint);
	layout->addWidget(m_query);
	layout->addLayout(checkRow);

	connect(m_completeOnly, &QCheckBox::toggled, this, [this](bool checked) {
		m_filter->setCompleteOnly(checked);
		updateDates();
	});
	connect(m_year, &QComboBox::activated, this, [this] {
		m_filter->setYear(m_year->currentData().toInt());
		updateCurrent();
		updateState();
	});
	connect(m_query, &QPushButton::clicked, session, &Session::queryDates);
	connect(m_cancel, &QPushButton::clicked, session, &Session::cancelQuery);
	connect(m_checkAll, &QPushButton::clicked, this, [this] {
		//Only those which are visible
		for (int row = 0; row < m_filter->rowCount(); row++)
			m_filter->setData(m_filter->index(row, 0), Qt::Checked, Qt::CheckStateRole);
	});
	connect(m_uncheckAll, &QPushButton::clicked, session, &Session::uncheckAll);
	connect(m_list, &QWidget::customContextMenuRequested, this, &DatesPanel::showContextMenu);
	connect(m_list->selectionModel(), &QItemSelectionModel::currentChanged, this, [this](const QModelIndex &current) {
		if (!m_updating && current.isValid())
			m_session->setCurrent(m_filter->mapToSource(current).row());
	});

	connect(session, &Session::datesChanged, this, &DatesPanel::updateDates);
	connect(session, &Session::datesStateChanged, this, &DatesPanel::updateState);
	connect(session, &Session::statsChanged, this, &DatesPanel::updateState);
	connect(session, &Session::currentChanged, this, &DatesPanel::updateCurrent);
	connect(session, &Session::checkedChanged, this, &DatesPanel::updateSelection);
	connect(session, &Session::queryProgress, this, [this](const QString &stage, double value) {
		m_progressText->setText(describeStage(stage));
		m_progress->setRange(0, 1000);
		m_progress->setValue(int(value * 1000));
	});
	updateDates();
	updateState();
}

void DatesPanel::updateDates()
{
	//Resetting the model also resets the current index of the view.
	m_updating = true;
	QVector<int> years;
	for (const DateEntry &entry : m_session->dates())
	{
		if (years.isEmpty() || years.last() != entry.date.year())
			years.append(entry.date.year());
	}
	const int year = m_year->currentData().toInt();
	m_year->clear();
	m_year->addItem(tr("All years"), 0);
	for (const int y : years)
		m_year->addItem(QString::number(y), y);
	m_year->setCurrentIndex(std::max(0, m_year->findData(year)));
	m_filter->setYear(m_year->currentData().toInt());
	m_updating = false;

	updateCurrent();
	updateState();
	updateSelection();
}

void DatesPanel::updateCurrent()
{
	m_updating = true;
	const QModelIndex index = m_filter->mapFromSource(m_filter->sourceModel()->index(m_session->current(), 0));
	if (index.isValid())
		m_list->setCurrentIndex(index);
	else
		m_list->selectionModel()->clear();
	m_updating = false;
}

void DatesPanel::updateSelection()
{
	const int count = m_session->checkedCount();
	m_checkedCount->setText(count > 0 ? tr("%n checked for export", nullptr, count) : tr("None checked"));
	m_uncheckAll->setEnabled(count > 0);
	m_checkAll->setEnabled(m_filter->rowCount() > 0);
}

void DatesPanel::updateState()
{
	using State = Session::DatesState;
	const State state = m_session->datesState();
	const bool wayback = m_session->provider() == Provider::Wayback;
	const bool querying = state == State::Querying;
	const auto &dates = m_session->dates();

	m_progressRow->setVisible(querying);
	m_cancel->setVisible(querying);
	if (querying && m_progress->value() == m_progress->maximum())
	{
		//No progress yet
		m_progress->setRange(0, 0);
		m_progressText->setText(describeStage({}));
	}

	//Coverage is not known for Wayback, or it's always complete.
	m_completeOnly->setVisible(!wayback);
	if (wayback && m_completeOnly->isChecked())
		m_completeOnly->setChecked(false);

	QString summary;
	if (!dates.isEmpty())
	{
		if (wayback)
		{
			summary = m_session->isAnalyzed() ? tr("%n different versions", nullptr, int(dates.size())) : tr("%n releases", nullptr, int(dates.size()));
		}
		else
		{
			const auto complete = std::count_if(dates.cbegin(), dates.cend(), [](const DateEntry &entry) { return entry.coverage.value_or(0) >= 1; });
			summary = tr("%n dates, %1 with full coverage", nullptr, int(dates.size())).arg(complete);
		}
	}
	m_summary->setText(summary);

	QString placeholder;
	switch (state)
	{
	case State::Idle:
		placeholder = tr("Dates appear here after you have selected a region.");
		break;
	case State::Pending:
		if (const auto stats = m_session->stats(m_session->zoom()))
			placeholder = wayback ? QString() : tr("This region has %1 tiles. Looking for dates may take a while.").arg(QLocale().toString(stats->tiles));
		break;
	case State::Empty:
		placeholder = tr("There is no imagery with this zoom level here. Try a lower one.");
		break;
	case State::Failed:
		placeholder = tr("The dates couldn't be loaded. Check your internet connection and proxy settings.") + QStringLiteral("\n\n") + m_session->datesError();
		break;
	case State::Ready:
	case State::Querying:
		if (!dates.isEmpty() && m_filter->rowCount() == 0)
			placeholder = tr("No dates match the filter.");
		break;
	}
	if (!dates.isEmpty() && state != State::Ready && state != State::Querying)
		placeholder.clear();
	m_placeholder->setText(placeholder);
	m_placeholder->setVisible(!placeholder.isEmpty());

	const bool canAnalyze = wayback && state == State::Ready && !m_session->isAnalyzed();
	m_query->setVisible((state == State::Pending && m_session->stats(m_session->zoom())) || state == State::Failed || canAnalyze);
	m_query->setText(canAnalyze ? tr("Find releases with changes") : state == State::Failed ? tr("Try again") : tr("Look for dates"));
	m_hint->setVisible(canAnalyze);
	m_hint->setText(tr("Most releases don't change the imagery here. This finds the ones that do, and when it was captured. It can take several minutes."));
}

void DatesPanel::showContextMenu(QPoint position)
{
	const QModelIndex index = m_list->indexAt(position);
	if (!index.isValid())
		return;
	const int row = m_filter->mapToSource(index).row();
	QMenu menu;
	menu.addAction(Theme::icon(QStringLiteral("compare")), tr("Compare current date with this one"), this, [this, row] { emit compareRequested(row); });
	const bool checked = m_session->dates()[row].checked;
	menu.addAction(checked ? tr("Uncheck") : tr("Check for export"), this, [this, row, checked] { m_session->setChecked(row, !checked); });
	menu.exec(m_list->viewport()->mapToGlobal(position));
}
