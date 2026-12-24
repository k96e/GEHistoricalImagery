#include "TestEnvironment.h"
#include "map/MapView.h"
#include "ui/ExportPanel.h"
#include "ui/MainWindow.h"
#include "ui/TaskPanel.h"
#include "ui/Theme.h"

#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDir>
#include <QListView>
#include <QMessageBox>
#include <QPushButton>
#include <QTest>
#include <QTimer>
#include <QToolButton>
#include <QWheelEvent>

class MainWindowTest : public QObject
{
	Q_OBJECT

	TestEnvironment environment;
	std::unique_ptr<MainWindow> window;
	MapView *map = nullptr;

	using State = Session::DatesState;

	QPushButton *exportButton() const
	{
		for (QPushButton *button : window->findChildren<QPushButton *>())
		{
			if (button->property("role") == QStringLiteral("primary"))
				return button;
		}
		return nullptr;
	}

	void drawRectangle()
	{
		map->setView({50.5, 10.5}, 8);
		map->setTool(MapView::Tool::Rectangle);
		const QPoint center = map->rect().center();
		QTest::mousePress(map, Qt::LeftButton, {}, center - QPoint(60, 60));
		QTest::mouseMove(map, center);
		QTest::mouseRelease(map, Qt::LeftButton, {}, center + QPoint(60, 60));
	}

private slots:
	void initTestCase() { Theme::apply(AppSettings::Theme::Light); }

	void init()
	{
		TestEnvironment::setMode("");
		AppSettings::instance().setValue("session/region", {});
		QDir(environment.directory.filePath("exports")).removeRecursively();
		window = std::make_unique<MainWindow>();
		window->resize(1280, 800);
		window->show();
		map = window->findChild<MapView *>();
		QVERIFY(QTest::qWaitForWindowExposed(window.get()));
	}

	void cleanup() { window.reset(); }

	void drawAndExport()
	{
		QVERIFY(!exportButton()->isEnabled());
		drawRectangle();
		QCOMPARE(map->tool(), MapView::Tool::Pan);
		QCOMPARE(window->session()->region().kind(), Region::Kind::Rectangle);
		QTRY_COMPARE(window->session()->datesState(), State::Ready);
		QVERIFY(exportButton()->isEnabled());
		//The most important button has to be visible without scrolling
		QVERIFY(exportButton()->visibleRegion().boundingRect().height() == exportButton()->height());

		window->session()->setChecked(1, true);
		window->session()->setChecked(2, true);
		QTest::mouseClick(exportButton(), Qt::LeftButton);
		const QDir exports(environment.directory.filePath("exports"));
		QTRY_COMPARE(exports.entryList({"*.tif"}, QDir::Files), QStringList({"GE_2010-01-01_z18.tif", "GE_2020-01-01_z18.tif"}));

		//Removing an export from the list keeps the file
		auto *queue = window->findChild<JobQueue *>();
		QTRY_COMPARE(queue->activeCount(), 0);
		const auto rows = window->findChildren<TaskRow *>();
		QCOMPARE(rows.size(), 2);
		for (QToolButton *button : rows.first()->findChildren<QToolButton *>())
		{
			if (button->isVisible() && button->accessibleName().startsWith("Remove"))
				button->click();
		}
		QTRY_COMPARE(queue->jobs().size(), 1);
		QCOMPARE(exports.entryList({"*.tif"}, QDir::Files).size(), 2);
	}

	void drawPolygon()
	{
		map->setView({50.5, 10.5}, 8);
		QTest::keyClick(window.get(), Qt::Key_P);
		QCOMPARE(map->tool(), MapView::Tool::Polygon);
		const QPoint center = map->rect().center();
		for (const QPoint &offset : {QPoint(-80, 0), QPoint(0, 80), QPoint(30, 30), QPoint(80, 0)})
			QTest::mouseClick(map, Qt::LeftButton, {}, center + offset);
		//Undo one, then finish by clicking on the first vertex
		QTest::keyClick(map, Qt::Key_Backspace);
		QTest::mouseClick(map, Qt::LeftButton, {}, center - QPoint(80, 0));
		QCOMPARE(window->session()->region().kind(), Region::Kind::Polygon);
		QCOMPARE(window->session()->region().vertices().size(), 3);

		//Drag the second vertex
		const LatLon before = window->session()->region().vertices()[1];
		QTest::mousePress(map, Qt::LeftButton, {}, center + QPoint(0, 80));
		QTest::mouseMove(map, center + QPoint(0, 100));
		QTest::mouseRelease(map, Qt::LeftButton, {}, center + QPoint(0, 100));
		QVERIFY(window->session()->region().vertices()[1].lat < before.lat);

		//Clicking on a handle without moving it doesn't change anything
		const Region region = window->session()->region();
		QTest::mouseClick(map, Qt::LeftButton, {}, center + QPoint(-40, 50));
		QCOMPARE(window->session()->region(), region);
		QCOMPARE(map->region(), region);
	}

	void escapeCancelsDrawing()
	{
		map->setTool(MapView::Tool::Polygon);
		QTest::mouseClick(map, Qt::LeftButton, {}, map->rect().center());
		QTest::keyClick(map, Qt::Key_Escape);
		QCOMPARE(map->tool(), MapView::Tool::Polygon);
		QTest::keyClick(map, Qt::Key_Escape);
		QCOMPARE(map->tool(), MapView::Tool::Pan);
		QVERIFY(window->session()->region().isEmpty());
	}

	void drawsAcrossAntimeridian()
	{
		map->setView({0, 180}, 8);
		map->setTool(MapView::Tool::Rectangle);
		const QPoint center = map->rect().center();
		QTest::mousePress(map, Qt::LeftButton, {}, center - QPoint(60, 60));
		QTest::mouseRelease(map, Qt::LeftButton, {}, center + QPoint(60, 60));
		const QRectF bounds = window->session()->region().bounds();
		QVERIFY(bounds.width() < 1);
		QVERIFY(bounds.left() < 180 && bounds.right() > 180);
	}

	void opensRegionFiles()
	{
		window->openRegionFile("test.kml");
		QTRY_COMPARE(window->session()->region().name(), QString("Test"));
		QCOMPARE(window->session()->region().vertices().size(), 3);
		//The map has moved there
		QVERIFY(qAbs(map->center().lat - 50.5) < 0.1);
	}

	void copiesCommand()
	{
		drawRectangle();
		QTRY_COMPARE(window->session()->datesState(), State::Ready);
		QMetaObject::invokeMethod(window->findChild<ExportPanel *>(), "copyCommandRequested");
		QVERIFY(QApplication::clipboard()->text().startsWith("GEHistoricalImagery download --provider TM --lower-left "));
	}

	void listFollowsSession()
	{
		drawRectangle();
		QTRY_COMPARE(window->session()->datesState(), State::Ready);
		auto *list = window->findChild<QListView *>("dates");
		QCOMPARE(list->currentIndex().data().toString(), QString("2020-01-01"));
		QTest::keyClick(map, Qt::Key_Left);
		QCOMPARE(list->currentIndex().data().toString(), QString("2010-01-01"));

		//Only complete ones
		window->findChild<QCheckBox *>("completeOnly")->setChecked(true);
		QCOMPARE(list->model()->rowCount(), 2);
		QCOMPARE(list->currentIndex().data().toString(), QString("2010-01-01"));
	}

	void closesAfterCancellingExports()
	{
		drawRectangle();
		QTRY_COMPARE(window->session()->datesState(), State::Ready);
		TestEnvironment::setMode("slow");
		QTest::mouseClick(exportButton(), Qt::LeftButton);
		auto *queue = window->findChild<JobQueue *>();
		QTRY_VERIFY(!queue->jobs().isEmpty() && queue->jobs().first()->progress() > 0);

		const auto answer = [](QMessageBox::StandardButton button) {
			QTimer::singleShot(100, [button] {
				if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
					box->button(button)->click();
			});
		};
		answer(QMessageBox::No);
		QVERIFY(!window->close());
		QCOMPARE(queue->jobs().first()->state(), Job::State::Running);

		//The window stays open until the backend has cleaned up.
		answer(QMessageBox::Yes);
		QVERIFY(!window->close());
		QTRY_VERIFY(!window->isVisible());
		QCOMPARE(queue->jobs().first()->state(), Job::State::Cancelled);
	}

	void scrollingDoesNotChangeOptions()
	{
		int count = 0;
		for (QWidget *widget : window->findChild<ExportPanel *>()->findChildren<QWidget *>())
		{
			auto *box = qobject_cast<QComboBox *>(widget);
			if (!box || !box->isVisible() || box->count() < 2)
				continue;
			const int index = box->currentIndex();
			for (const int delta : {120, -120})
			{
				QWheelEvent event(QPointF(5, 5), box->mapToGlobal(QPointF(5, 5)), {}, {0, delta}, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
				QApplication::sendEvent(box, &event);
				QCOMPARE(box->currentIndex(), index);
			}
			count++;
		}
		QVERIFY(count >= 1);
	}

	void restoresState()
	{
		drawRectangle();
		window->session()->setZoom(13);
		const Region region = window->session()->region();
		const LatLon center = map->center();
		window->close();

		MainWindow restored;
		QCOMPARE(restored.session()->zoom(), 13);
		QCOMPARE(restored.findChild<MapView *>()->center().lat, center.lat);
		const QRectF expected = region.bounds(), actual = restored.session()->region().bounds();
		QVERIFY(qAbs(expected.left() - actual.left()) < 1e-6 && qAbs(expected.top() - actual.top()) < 1e-6);
		AppSettings::instance().setValue("session/zoom", {});
	}
};

QTEST_MAIN(MainWindowTest)
#include "tst_mainwindow.moc"
