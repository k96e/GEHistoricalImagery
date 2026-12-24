#include "TestEnvironment.h"
#include "core/JobQueue.h"
#include "core/Session.h"

#include <QFile>
#include <QFileInfo>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTest>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

class SessionTest : public QObject
{
	Q_OBJECT

	using State = Session::DatesState;
	TestEnvironment environment;
	const Region region = Region::rectangle({50, 10}, {51, 11});

private slots:
	void cleanup() { TestEnvironment::setMode(""); }

	void queriesDatesAutomatically()
	{
		Session session;
		session.connectBackend();
		QCOMPARE(session.datesState(), State::Idle);
		session.setRegion(region);
		QTRY_COMPARE(session.datesState(), State::Ready);

		//The highest level with few enough tiles
		QCOMPARE(session.zoom(), 18);
		QCOMPARE(session.dates().size(), 3);
		//The newest one is incomplete
		QCOMPARE(session.currentEntry()->date, QDate(2020, 1, 1));
		QCOMPARE(session.exportDates(), QVector<QDate>{QDate(2020, 1, 1)});
		QCOMPARE(session.rasterFormats().size(), 2);
		QCOMPARE(session.backendVersion(), QString("1.2.3"));
	}

	void asksBeforeLongQueries()
	{
		Session session;
		session.setZoom(20);
		session.setRegion(region);
		QTRY_VERIFY(session.stats(20));
		QCOMPARE(session.datesState(), State::Pending);
		session.queryDates();
		QTRY_COMPARE(session.datesState(), State::Ready);
	}

	void keepsSelectionAfterChangingRegion()
	{
		Session session;
		session.setRegion(region);
		QTRY_COMPARE(session.datesState(), State::Ready);
		session.setCurrent(2);
		session.setChecked(0, true);
		session.setChecked(2, true);
		QCOMPARE(session.exportDates().size(), 2);

		session.setRegion(Region::rectangle({50, 10}, {51, 11.5}));
		QCOMPARE(session.datesState(), State::Pending);
		QTRY_COMPARE(session.datesState(), State::Ready);
		QCOMPARE(session.currentEntry()->date, QDate(2010, 1, 1));
	}

	void stepsChronologically()
	{
		Session session;
		session.setRegion(region);
		QTRY_COMPARE(session.datesState(), State::Ready);
		session.stepCurrent(1);
		QCOMPARE(session.currentEntry()->date, QDate(2024, 1, 1));
		session.stepCurrent(1);
		QCOMPARE(session.currentEntry()->date, QDate(2024, 1, 1));
		session.stepCurrent(-2);
		QCOMPARE(session.currentEntry()->date, QDate(2010, 1, 1));
	}

	void waybackShowsReleasesImmediately()
	{
		Session session;
		session.setProvider(Provider::Wayback);
		session.setRegion(region);
		QTRY_COMPARE(session.datesState(), State::Ready);
		QCOMPARE(session.dates().size(), 3);
		QVERIFY(!session.isAnalyzed());
		QCOMPARE(session.currentEntry()->date, QDate(2023, 6, 1));

		//The version which was still current in 2023, although older ones arrive first
		QSignalSpy spy(&session, &Session::currentChanged);
		session.queryDates();
		QTRY_VERIFY(session.isAnalyzed() && session.datesState() == State::Ready);
		QCOMPARE(session.dates().size(), 2);
		QCOMPARE(session.currentEntry()->date, QDate(2022, 6, 1));
		QCOMPARE(session.currentEntry()->captures.size(), 2);
		QCOMPARE(session.currentEntry()->captures[0].polygons.size(), 1);

		//Releases don't depend on the zoom level, but capture dates do
		session.setZoom(session.zoom() + 1);
		QTRY_COMPARE(session.dates().size(), 3);
	}

	void cancelQuery()
	{
		TestEnvironment::setMode("slow");
		Session session;
		session.setRegion(region);
		QSignalSpy progress(&session, &Session::queryProgress);
		QTRY_VERIFY(progress.size() > 2);
		session.cancelQuery();
		QCOMPARE(session.datesState(), State::Pending);

		TestEnvironment::setMode("");
		session.queryDates();
		QTRY_COMPARE(session.datesState(), State::Ready);
	}

	void reportsProblems()
	{
		Session session;
		TestEnvironment::setMode("empty");
		session.setRegion(region);
		QTRY_COMPARE(session.datesState(), State::Empty);

		TestEnvironment::setMode("fail");
		session.queryDates();
		QTRY_COMPARE(session.datesState(), State::Failed);
		QCOMPARE(session.datesError(), QString("Something went wrong"));

		TestEnvironment::setMode("crash");
		session.queryDates();
		QTRY_COMPARE(session.datesState(), State::Failed);
		QVERIFY(!session.datesError().isEmpty());

		session.setRegion(Region::rectangle({81, 10}, {82, 11}));
		QTRY_COMPARE(session.regionError(), QString("The region is too far north"));
		QCOMPARE(session.datesState(), State::Failed);
	}

	void missingBackend()
	{
		qputenv("GEHI_BACKEND", "/nonexistent");
		Session session;
		QSignalSpy unavailable(session.service(), &ServiceClient::unavailable);
		session.connectBackend();
		session.setRegion(region);
		QTRY_COMPARE(session.datesState(), State::Failed);
		QVERIFY(!unavailable.isEmpty());
		qputenv("GEHI_BACKEND", FAKE_BACKEND);
	}

	void brokenBackend()
	{
		//Looks like a program, but can't be started
		const QString path = environment.directory.filePath("broken.exe");
#ifdef Q_OS_WIN
		//Don't use an invalid file here, because Windows may wait for the user to close an error message.
		QVERIFY(QFile::copy(FAKE_BACKEND, path));
		const HANDLE lock = CreateFileW(reinterpret_cast<const wchar_t *>(path.utf16()), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
		QVERIFY(lock != INVALID_HANDLE_VALUE);
		const auto unlock = qScopeGuard([lock] { CloseHandle(lock); });
#else
		QFile broken(path);
		QVERIFY(broken.open(QIODevice::WriteOnly));
		broken.write("This is not a program");
		broken.close();
		QVERIFY(broken.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
#endif
		qputenv("GEHI_BACKEND", path.toLocal8Bit());

		Session session;
		QSignalSpy unavailable(session.service(), &ServiceClient::unavailable);
		session.connectBackend();
		session.setRegion(region);
		QTRY_COMPARE(session.datesState(), State::Failed);
		QVERIFY(!unavailable.isEmpty());

		JobQueue queue;
		Job *job = queue.add(createRequest("broken.tif"));
		Job *next = queue.add(createRequest("broken2.tif"));
		QTRY_COMPARE(next->state(), Job::State::Failed);
		QCOMPARE(job->state(), Job::State::Failed);
		QCOMPARE(queue.activeCount(), 0);
		qputenv("GEHI_BACKEND", FAKE_BACKEND);
	}

	ExportRequest createRequest(const QString &name)
	{
		ExportRequest request;
		request.region = region;
		request.zoom = 15;
		request.dates = {QDate(2020, 1, 1)};
		request.output = environment.directory.filePath(name);
		return request;
	}

	void runsJobsInOrder()
	{
		JobQueue queue;
		QSignalSpy idle(&queue, &JobQueue::idle);
		Job *first = queue.add(createRequest("1.tif"));
		Job *second = queue.add(createRequest("2.tif"));
		QCOMPARE(first->state(), Job::State::Running);
		QCOMPARE(second->state(), Job::State::Queued);
		QCOMPARE(queue.activeCount(), 2);
		QVERIFY(idle.wait());
		QCOMPARE(first->state(), Job::State::Succeeded);
		QCOMPARE(second->state(), Job::State::Succeeded);
		QVERIFY(QFileInfo::exists(second->request().output));
		QCOMPARE(first->tilesTotal(), 4);
		QCOMPARE(first->tilesDownloaded(), 3);
		QCOMPARE(first->dates().size(), 2);
		QVERIFY(!first->dates()[1].date.isValid());
		QCOMPARE(first->log(), QStringList("Substituting imagery"));
		queue.removeFinished();
		QVERIFY(queue.jobs().isEmpty());
	}

	void cancelsAndRetriesJobs()
	{
		TestEnvironment::setMode("slow");
		JobQueue queue;
		QSignalSpy idle(&queue, &JobQueue::idle);
		Job *job = queue.add(createRequest("3.tif"));
		Job *waiting = queue.add(createRequest("4.tif"));
		QTRY_VERIFY(job->progress() > 0);
		queue.cancelAll();
		QVERIFY(idle.wait());
		QCOMPARE(job->state(), Job::State::Cancelled);
		QCOMPARE(waiting->state(), Job::State::Cancelled);

		TestEnvironment::setMode("");
		queue.retry(job);
		QTRY_COMPARE(job->state(), Job::State::Succeeded);
	}

	void continuesAfterFailedJob()
	{
		JobQueue queue;
		Job *failing = queue.add(createRequest("missing/folder/5.tif"));
		Job *next = queue.add(createRequest("6.tif"));
		QTRY_COMPARE(next->state(), Job::State::Succeeded);
		QCOMPARE(failing->state(), Job::State::Failed);
		QCOMPARE(failing->error(), QString("Error saving file"));
	}
};

QTEST_GUILESS_MAIN(SessionTest)
#include "tst_session.moc"
