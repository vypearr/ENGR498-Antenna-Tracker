from flask import Flask, render_template
from datetime import datetime

from database import (
    init_db,
    get_latest_telemetry,
    get_recent_telemetry,
    get_recent_sessions
)

app = Flask(__name__)

init_db()


def format_time(timestamp):
    if timestamp is None:
        return "-"

    return datetime.fromtimestamp(timestamp).strftime(
        "%Y-%m-%d %H:%M:%S"
    )


@app.route("/")
def dashboard():
    latest = get_latest_telemetry()
    telemetry = get_recent_telemetry(20)
    sessions = get_recent_sessions(10)

    return render_template(
        "dashboard.html",
        latest=latest,
        telemetry=telemetry,
        sessions=sessions,
        format_time=format_time
    )


if __name__ == "__main__":
    app.run(
        host="0.0.0.0",
        port=5000,
        debug=True
    )
