import sqlite3
import time
from pathlib import Path

DB_PATH = Path(__file__).with_name("antenna_tracker.db")


def get_connection():
    conn = sqlite3.connect(DB_PATH)
    conn.row_factory = sqlite3.Row
    conn.execute("PRAGMA foreign_keys = ON")
    return conn


def init_db():
    with get_connection() as conn:
        conn.executescript("""
        CREATE TABLE IF NOT EXISTS sessions (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            satellite_id INTEGER NOT NULL,
            satellite_name TEXT NOT NULL,
            start_time INTEGER NOT NULL,
            end_time INTEGER,
            status TEXT NOT NULL DEFAULT 'active'
        );

        CREATE TABLE IF NOT EXISTS telemetry (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            session_id INTEGER NOT NULL,
            timestamp INTEGER NOT NULL,
            azimuth REAL NOT NULL,
            elevation REAL NOT NULL,
            command TEXT,
            stm32_status TEXT,
            stm32_response TEXT,

            FOREIGN KEY(session_id)
                REFERENCES sessions(id)
                ON DELETE CASCADE
        );

        CREATE INDEX IF NOT EXISTS idx_telemetry_timestamp
        ON telemetry(timestamp);
        """)


def create_session(satellite_id, satellite_name):
    with get_connection() as conn:
        cursor = conn.execute("""
            INSERT INTO sessions
            (satellite_id, satellite_name, start_time)
            VALUES (?, ?, ?)
        """, (
            satellite_id,
            satellite_name,
            int(time.time())
        ))

        return cursor.lastrowid


def end_session(session_id):
    with get_connection() as conn:
        conn.execute("""
            UPDATE sessions
            SET end_time = ?, status = 'completed'
            WHERE id = ?
        """, (
            int(time.time()),
            session_id
        ))


def log_telemetry(session_id, timestamp, azimuth,
                  elevation, command, stm32_status,
                  stm32_response):
    with get_connection() as conn:
        conn.execute("""
            INSERT INTO telemetry (
                session_id,
                timestamp,
                azimuth,
                elevation,
                command,
                stm32_status,
                stm32_response
            )
            VALUES (?, ?, ?, ?, ?, ?, ?)
        """, (
            session_id,
            timestamp,
            azimuth,
            elevation,
            command,
            stm32_status,
            stm32_response
        ))


def get_latest_telemetry():
    with get_connection() as conn:
        return conn.execute("""
            SELECT telemetry.*, sessions.satellite_name
            FROM telemetry
            JOIN sessions
                ON telemetry.session_id = sessions.id
            ORDER BY telemetry.timestamp DESC
            LIMIT 1
        """).fetchone()


def get_recent_telemetry(limit=20):
    with get_connection() as conn:
        return conn.execute("""
            SELECT *
            FROM telemetry
            ORDER BY timestamp DESC
            LIMIT ?
        """, (limit,)).fetchall()


def get_recent_sessions(limit=10):
    with get_connection() as conn:
        return conn.execute("""
            SELECT *
            FROM sessions
            ORDER BY start_time DESC
            LIMIT ?
        """, (limit,)).fetchall()
