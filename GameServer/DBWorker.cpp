#include "pch.h"
#include "DBWorker.h"
#include "JobQueue.h"   // for DoAsync callback dispatch

// ============================================================
//  Singleton
// ============================================================
DBWorker& DBWorker::Instance()
{
	static DBWorker instance;
	return instance;
}

// ============================================================
//  Start
// ============================================================
void DBWorker::Start()
{
	{
		std::lock_guard<std::mutex> lock(_mutex);
		if (_running)
			return;
		_running = true;
		_stop    = false;
	}
	_thread = std::thread(&DBWorker::Run, this);
	std::cout << "[DBWorker] Started" << std::endl;
}

// ============================================================
//  Stop
//  Waits for all pending tasks to complete before returning.
// ============================================================
void DBWorker::Stop()
{
	{
		std::lock_guard<std::mutex> lock(_mutex);
		if (!_running)
			return;
		_stop = true;
	}
	_cv.notify_all();

	if (_thread.joinable())
		_thread.join();

	_running = false;
	std::cout << "[DBWorker] Stopped" << std::endl;
}

// ============================================================
//  Post  —  fire-and-forget
// ============================================================
void DBWorker::Post(DBTask task)
{
	{
		std::lock_guard<std::mutex> lock(_mutex);
		_queue.push(std::move(task));
	}
	_cv.notify_one();
}

// ============================================================
//  PostWithCallback
//  dbWork  : runs on DB thread
//  onComplete : dispatched to callbackQueue (game thread) after dbWork
// ============================================================
void DBWorker::PostWithCallback(DBTask           dbWork,
                                shared_ptr<JobQueue> callbackQueue,
                                DBTask           onComplete)
{
	// mutable: keeps captured variables non-const so std::move(complete)
	//          binds as a non-const rvalue.  Without mutable, MSVC raises
	//          C2664 ('const DBTask&&' cannot bind to 'CallbackType&&').
	Post([dbWork   = std::move(dbWork),
	      cbQueue  = std::move(callbackQueue),
	      complete = std::move(onComplete)]() mutable
	{
		dbWork();   // execute DB work on this thread

		// Push the completion back onto the game's job queue
		if (cbQueue && complete)
			cbQueue->DoAsync(std::move(complete));
	});
}

// ============================================================
//  Run  —  DB thread loop
// ============================================================
void DBWorker::Run()
{
	while (true)
	{
		DBTask task;
		{
			std::unique_lock<std::mutex> lock(_mutex);

			// Wait until there is work or a stop signal
			_cv.wait(lock, [this]() {
				return !_queue.empty() || _stop;
			});

			// Drain remaining tasks even after stop is requested
			if (_queue.empty())
				break;

			task = std::move(_queue.front());
			_queue.pop();
		}

		// Execute outside the lock so other threads can keep posting
		if (task)
			task();
	}
}
