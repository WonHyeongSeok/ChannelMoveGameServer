#include "pch.h"
#include "IDBManager.h"
#include "DBManager.h"

// Default to the SQLite implementation.
// To switch to MySQL, set GDBManager = &DBManagerMySQL::Instance()
// in GameServer.cpp before calling any handler.
IDBManager* GDBManager = &DBManager::Instance();
