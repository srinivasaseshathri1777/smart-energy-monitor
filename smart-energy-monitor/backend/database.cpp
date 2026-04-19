/*
 * database.cpp
 * Implementation of file-based database operations.
 * Stores energy usage records in a simple text file.
 */

#include "database.h"
#include <fstream>
#include <iostream>
#include <sstream>
#include <iomanip>
#include <chrono>
#include <ctime>
#include <algorithm>

Database::Database(const std::string& dataPath)
    : dbPath_(dataPath), nextId_(1) {}

Database::~Database() = default;

static std::string getLocalTimestamp() {
    auto now = std::chrono::system_clock::now();
    auto time = std::chrono::system_clock::to_time_t(now);
    std::tm tm;
#ifdef _WIN32
    localtime_s(&tm, &time);
#else
    localtime_r(&time, &tm);
#endif
    std::ostringstream oss;
    oss << std::put_time(&tm, "%Y-%m-%d %H:%M:%S");
    return oss.str();
}

bool Database::initialize() {
    std::lock_guard<std::mutex> lock(mutex_);

    std::ifstream ifs(dbPath_);
    if (!ifs) {
        std::ofstream ofs(dbPath_, std::ios::app);
        if (!ofs) {
            std::cerr << "[DB ERROR] Cannot create data file: " << dbPath_ << std::endl;
            return false;
        }
        nextId_ = 1;
        std::cout << "[DB] Created new data file: " << dbPath_ << std::endl;
        return true;
    }

    std::string line;
    int maxId = 0;
    while (std::getline(ifs, line)) {
        if (line.empty()) continue;
        std::istringstream iss(line);
        std::string idStr;
        if (!std::getline(iss, idStr, '|')) continue;
        try {
            maxId = std::max(maxId, std::stoi(idStr));
        } catch (...) {
            continue;
        }
    }

    nextId_ = maxId + 1;
    std::cout << "[DB] Data file ready. Next record ID=" << nextId_ << std::endl;
    return true;
}

std::string Database::escapeField(const std::string& value) const {
    std::string escaped;
    escaped.reserve(value.size());
    for (char ch : value) {
        if (ch == '|') {
            escaped += '/';
        } else if (ch == '\n' || ch == '\r') {
            escaped += ' ';
        } else {
            escaped += ch;
        }
    }
    return escaped;
}

std::string Database::unescapeField(const std::string& value) const {
    return value;
}

bool Database::insertRecord(const std::string& appliance, double power) {
    if (appliance.empty() || power < 0.0) {
        return false;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    std::ofstream ofs(dbPath_, std::ios::app);
    if (!ofs) {
        std::cerr << "[DB ERROR] Cannot open file for append: " << dbPath_ << std::endl;
        return false;
    }

    std::string safeAppliance = escapeField(appliance);
    std::string timestamp = getLocalTimestamp();

    ofs << nextId_ << '|' << safeAppliance << '|' << power << '|' << timestamp << '\n';
    if (!ofs.good()) {
        std::cerr << "[DB ERROR] Failed to write record to file." << std::endl;
        return false;
    }

    nextId_++;
    return true;
}

std::vector<EnergyRecord> Database::getAllRecords() {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<EnergyRecord> records;
    std::ifstream ifs(dbPath_);
    if (!ifs) {
        return records;
    }

    std::string line;
    while (std::getline(ifs, line)) {
        if (line.empty()) continue;
        std::istringstream iss(line);
        std::string idStr;
        std::string appliance;
        std::string powerStr;
        std::string timestamp;

        if (!std::getline(iss, idStr, '|')) continue;
        if (!std::getline(iss, appliance, '|')) continue;
        if (!std::getline(iss, powerStr, '|')) continue;
        if (!std::getline(iss, timestamp)) continue;

        try {
            EnergyRecord record;
            record.id = std::stoi(idStr);
            record.appliance = unescapeField(appliance);
            record.power = std::stod(powerStr);
            record.timestamp = timestamp;
            records.push_back(record);
        } catch (...) {
            continue;
        }
    }

    return records;
}
