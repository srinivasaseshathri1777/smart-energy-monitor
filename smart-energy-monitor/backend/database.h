/*
 * database.h
 * Header file for file-based database operations.
 * Implements a lightweight CSV-style storage for energy usage records.
 */

#pragma once
#include <string>
#include <vector>
#include <mutex>

// Represents one row in the energy_data database
struct EnergyRecord {
    int id;
    std::string appliance;
    double power;
    std::string timestamp;
};

class Database {
public:
    explicit Database(const std::string& dataPath);
    ~Database();

    bool initialize();
    bool insertRecord(const std::string& appliance, double power);
    std::vector<EnergyRecord> getAllRecords();

private:
    std::string dbPath_;
    int nextId_;
    std::mutex mutex_;

    std::string escapeField(const std::string& value) const;
    std::string unescapeField(const std::string& value) const;
};
