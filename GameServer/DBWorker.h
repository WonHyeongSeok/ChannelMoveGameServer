#pragma once

// ============================================================
//  DBWorker  (singleton)
//
//  A single dedicated background thread that serializes all
//  SQLite I/O.  SQLite works best with one writer at a time;
//  this design avoids multi-writer contention entirely.
//
//  Usage
//  ─────
//  // Fire-and-forget (e.g. save on disconnect)
//  DBWorker::Instance().Post([]() {
//      DBManager::Instance().SaveCharacter(player);
//  });
//
//  // With callback posted back to the game's job queue
//  DBWorker::Instance().PostWithCallback(
//      // DB work (runs on DB thread)
//      [player, name]() { DBManager::Instance().LoadOrCreateCharacter(name, player); },
//      // Completion (posted to jobQueue, runs on game thread)
//      jobQueue, [session]() { session->OnDBLoginComplete(); }
//  );
// ============================================================

using DBTask = std::function<void()>;

class JobQueue;  // forward — avoid heavy header pull

class DBWorker
{
public:
	static DBWorker& Instance();

	// Start the background thread.  Call once at server startup.
	void Start();

	// Drain the queue and stop the thread.  Call before process exit.
	void Stop();

	// Post a DB task.  Returns immediately; task runs on the DB thread.
	void Post(DBTask task);

	// Post a DB task with a completion callback.
	// `onComplete` is dispatched via `callbackQueue->DoAsync` after `dbWork` finishes.
	void PostWithCallback(DBTask dbWork,
	                      shared_ptr<JobQueue> callbackQueue,
	                      DBTask onComplete);

private:
	DBWorker() = default;
	~DBWorker() { Stop(); }

	void Run();   // thread entry point

	std::thread              _thread;
	std::queue<DBTask>       _queue;
	std::mutex               _mutex;
	std::condition_variable  _cv;
	bool                     _running = false;
	bool                     _stop    = false;
};
