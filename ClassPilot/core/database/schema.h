#pragma once

namespace classpilot::storage {

inline constexpr int SchemaVersion = 2;

inline constexpr const char *SchemaV1[] = {
    R"(CREATE TABLE classrooms (
        id TEXT PRIMARY KEY NOT NULL,
        name TEXT NOT NULL,
        location TEXT NOT NULL,
        created_at TEXT NOT NULL
    ))",
    R"(CREATE TABLE devices (
        id TEXT PRIMARY KEY NOT NULL,
        classroom_id TEXT NOT NULL REFERENCES classrooms(id),
        name TEXT NOT NULL,
        type TEXT NOT NULL CHECK (type IN ('projector','light','air_conditioner','curtain','environment_sensor')),
        last_seen TEXT,
        last_state_json TEXT NOT NULL DEFAULT '{}',
        metadata_json TEXT NOT NULL DEFAULT '{}',
        UNIQUE (id, classroom_id)
    ))",
    R"(CREATE TABLE telemetry_records (
        id INTEGER PRIMARY KEY,
        device_id TEXT NOT NULL,
        classroom_id TEXT NOT NULL,
        timestamp TEXT NOT NULL,
        temperature REAL NOT NULL CHECK (temperature BETWEEN 10 AND 40),
        humidity REAL NOT NULL CHECK (humidity BETWEEN 0 AND 100),
        illuminance REAL NOT NULL CHECK (illuminance BETWEEN 0 AND 2000),
        payload_json TEXT NOT NULL,
        FOREIGN KEY (device_id, classroom_id) REFERENCES devices(id, classroom_id)
    ))",
    R"(CREATE TABLE command_records (
        id INTEGER PRIMARY KEY,
        command_id TEXT NOT NULL UNIQUE CHECK (length(command_id) > 0),
        device_id TEXT NOT NULL,
        classroom_id TEXT NOT NULL,
        command TEXT NOT NULL CHECK (length(command) > 0),
        params_json TEXT NOT NULL,
        status TEXT NOT NULL CHECK (status IN ('pending','succeeded','failed','timed_out')),
        result_json TEXT,
        created_at TEXT NOT NULL,
        finished_at TEXT,
        FOREIGN KEY (device_id, classroom_id) REFERENCES devices(id, classroom_id)
    ))",
    R"(CREATE TABLE scenes (
        id TEXT PRIMARY KEY NOT NULL,
        name TEXT NOT NULL,
        description TEXT NOT NULL,
        actions_json TEXT NOT NULL,
        updated_at TEXT NOT NULL
    ))",
    R"(CREATE TABLE schedules (
        id TEXT PRIMARY KEY NOT NULL CHECK (length(id) > 0),
        name TEXT NOT NULL CHECK (length(trim(name)) > 0),
        classroom_id TEXT NOT NULL REFERENCES classrooms(id),
        scene_id TEXT NOT NULL REFERENCES scenes(id),
        execute_at TEXT NOT NULL,
        enabled INTEGER NOT NULL CHECK (enabled IN (0,1)),
        repeat_type TEXT NOT NULL DEFAULT 'once' CHECK (repeat_type = 'once'),
        last_executed_at TEXT,
        created_at TEXT NOT NULL
    ))",
    R"(CREATE TABLE alarms (
        id TEXT PRIMARY KEY NOT NULL CHECK (length(id) > 0),
        device_id TEXT NOT NULL,
        classroom_id TEXT NOT NULL,
        level TEXT NOT NULL CHECK (level IN ('info','warning','error')),
        type TEXT NOT NULL CHECK (length(type) > 0),
        message TEXT NOT NULL,
        status TEXT NOT NULL CHECK (status IN ('open','acknowledged')),
        created_at TEXT NOT NULL,
        acknowledged_at TEXT,
        remark TEXT NOT NULL DEFAULT '',
        FOREIGN KEY (device_id, classroom_id) REFERENCES devices(id, classroom_id)
    ))",
    R"(CREATE TABLE communication_logs (
        id INTEGER PRIMARY KEY,
        device_id TEXT,
        classroom_id TEXT,
        direction TEXT NOT NULL CHECK (direction IN ('in','out','local')),
        msg_type TEXT NOT NULL,
        summary TEXT NOT NULL,
        raw_message TEXT NOT NULL,
        result TEXT NOT NULL,
        timestamp TEXT NOT NULL
    ))",
    "CREATE INDEX devices_classroom ON devices(classroom_id, id)",
    "CREATE INDEX telemetry_time ON telemetry_records(timestamp, id)",
    "CREATE INDEX telemetry_device_time ON telemetry_records(device_id, timestamp, id)",
    "CREATE INDEX telemetry_classroom_time ON telemetry_records(classroom_id, timestamp, id)",
    "CREATE INDEX command_time ON command_records(created_at, id)",
    "CREATE INDEX command_device_time ON command_records(device_id, created_at, id)",
    "CREATE INDEX alarm_time ON alarms(created_at, id)",
    "CREATE INDEX alarms_open_device_type ON alarms(device_id, type, status)",
    "CREATE INDEX schedules_due ON schedules(enabled, execute_at)",
    "CREATE INDEX log_time ON communication_logs(timestamp, id)",
    "CREATE INDEX log_device_time ON communication_logs(device_id, timestamp, id)"
};

inline constexpr const char *MigrationV2[] = {
    "ALTER TABLE schedules ADD COLUMN execution_status TEXT NOT NULL DEFAULT ''",
    "ALTER TABLE schedules ADD COLUMN execution_result TEXT NOT NULL DEFAULT ''",
    "CREATE INDEX open_alarm_index ON alarms(status, device_id, type)"
};

} // namespace classpilot::storage
