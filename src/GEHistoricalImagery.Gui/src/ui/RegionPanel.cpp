#include "RegionPanel.h"

#include "Widgets.h"

#include <QBoxLayout>
#include <QLocale>
#include <QSignalBlocker>
#include <QSlider>

/// Average size of a tile, to estimate the size of the download
static constexpr double BytesPerTile = 14 * 1024;

RegionPanel::RegionPanel(Session *session, QWidget *parent)
	: QWidget(parent)
	, m_session(session)
	, m_provider(new SegmentedControl({tr("Google Earth"), tr("Esri Wayback")}, this))
	, m_region(createLabel({}, "heading", this))
	, m_regionDetails(createLabel({}, "secondary", this))
	, m_editButton(nullptr)
	, m_zoom(new QSlider(Qt::Horizontal, this))
	, m_zoomValue(createLabel({}, "heading", this))
	, m_zoomDetails(createLabel({}, "secondary", this))
{
	m_provider->button(0)->setToolTip(tr("Google Earth Time Machine: imagery by capture date, up to several decades back"));
	m_provider->button(1)->setToolTip(tr("Esri World Imagery Wayback: all releases of Esri's world imagery since 2014"));

	auto *edit = createToolButton(QStringLiteral("edit"), tr("Enter coordinates…"), this);
	connect(edit, &QToolButton::clicked, this, &RegionPanel::editCoordinatesRequested);
	m_editButton = edit;

	m_zoom->setPageStep(1);
	m_zoom->setTickPosition(QSlider::TicksBelow);
	m_zoom->setTickInterval(1);
	m_zoom->setAccessibleName(tr("Zoom level"));
	m_zoomDetails->setMinimumHeight(m_zoomDetails->fontMetrics().height() * 2 + 4);
	m_zoomDetails->setAlignment(Qt::AlignTop | Qt::AlignLeft);

	auto *regionText = new QVBoxLayout;
	regionText->setSpacing(1);
	regionText->addWidget(m_region);
	regionText->addWidget(m_regionDetails);
	auto *regionRow = new QHBoxLayout;
	regionRow->addLayout(regionText, 1);
	regionRow->addWidget(edit, 0, Qt::AlignTop);

	auto *zoomHeader = new QHBoxLayout;
	zoomHeader->addWidget(createLabel(tr("Zoom level"), "heading", this), 1);
	m_zoomValue->setWordWrap(false);
	zoomHeader->addWidget(m_zoomValue);

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(6);
	layout->addWidget(m_provider);
	layout->addSpacing(4);
	layout->addLayout(regionRow);
	layout->addSpacing(4);
	layout->addLayout(zoomHeader);
	layout->addWidget(m_zoom);
	layout->addWidget(m_zoomDetails);

	connect(m_provider, &SegmentedControl::activated, session, [session](int index) { session->setProvider(index == 1 ? Provider::Wayback : Provider::TimeMachine); });
	connect(m_zoom, &QSlider::valueChanged, session, &Session::setZoom);
	connect(session, &Session::providerChanged, this, &RegionPanel::updateZoom);
	connect(session, &Session::zoomChanged, this, &RegionPanel::updateZoom);
	connect(session, &Session::regionChanged, this, &RegionPanel::updateRegion);
	connect(session, &Session::statsChanged, this, [this] {
		updateRegion();
		updateZoom();
	});
	updateRegion();
	updateZoom();
}

void RegionPanel::updateRegion()
{
	const Region &region = m_session->region();
	if (region.isEmpty())
	{
		m_region->setText(tr("No region selected"));
		m_regionDetails->setText(tr("Draw one on the map, or enter its coordinates."));
		setRole(m_regionDetails, "secondary");
		return;
	}

	const QSizeF size = region.size();
	const QLocale locale;
	const auto length = [&locale](double meters) {
		return meters < 1000 ? tr("%1 m").arg(locale.toString(meters, 'f', 0)) : tr("%1 km").arg(locale.toString(meters / 1000, 'f', 2));
	};
	const QString dimensions = length(size.width()) + QStringLiteral(" × ") + length(size.height());

	m_region->setText(!region.name().isEmpty() ? region.name() : region.kind() == Region::Kind::Rectangle ? tr("Rectangle") : tr("Polygon"));
	if (!m_session->regionError().isEmpty())
	{
		m_regionDetails->setText(m_session->regionError());
		setRole(m_regionDetails, "error");
	}
	else
	{
		m_regionDetails->setText(m_session->regionArea() > 0 ? formatArea(m_session->regionArea()) + QStringLiteral("  ·  ") + dimensions : dimensions);
		setRole(m_regionDetails, "secondary");
	}
}

void RegionPanel::updateZoom()
{
	m_provider->setCurrentIndex(m_session->provider() == Provider::Wayback ? 1 : 0);

	const QSignalBlocker blocker(m_zoom);
	m_zoom->setRange(m_session->minZoom(), Session::MaxZoom);
	m_zoom->setValue(m_session->zoom());
	m_zoomValue->setText(QString::number(m_session->zoom()));

	const auto stats = m_session->stats(m_session->zoom());
	if (!stats)
	{
		m_zoomDetails->setText({});
		return;
	}

	const QLocale locale;
	const QString tiles = stats->exact ? locale.toString(stats->tiles) : tr("about %1").arg(locale.toString(stats->tiles));
	m_zoomDetails->setText(tr("%1 m per pixel  ·  %2 × %3 pixels").arg(locale.toString(stats->metersPerPixel, 'g', 3), locale.toString(stats->width), locale.toString(stats->height))
		+ QLatin1Char('\n') + tr("%1 tiles  ·  about %2 to download").arg(tiles, formatFileSize(double(stats->tiles) * BytesPerTile)));
	setRole(m_zoomDetails, stats->tiles > Session::LargeTileCount ? "warning" : "secondary");
	m_zoomDetails->setToolTip(stats->tiles > Session::LargeTileCount ? tr("This could take a very long time and may fail. Choose a lower zoom level or a smaller region.") : QString());
}
