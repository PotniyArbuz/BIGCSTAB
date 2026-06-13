import uuid
from datetime import datetime
from typing import Any, Optional

from sqlalchemy import desc, select

from database import SessionLocal
from models import Job


def parse_datetime(value: Any) -> Optional[datetime]:
    if value is None:
        return None

    if isinstance(value, datetime):
        return value

    if isinstance(value, str):
        normalized = value

        if normalized.endswith("Z"):
            normalized = normalized[:-1] + "+00:00"

        return datetime.fromisoformat(normalized)

    return None


def parse_job_uuid(job_id: str) -> uuid.UUID:
    return uuid.UUID(str(job_id))


def metadata_to_job_fields(metadata: dict[str, Any]) -> dict[str, Any]:
    cpp = metadata.get("cpp") or {}
    error = metadata.get("error")

    error_message = None

    if isinstance(error, dict):
        error_message = error.get("message")
    elif error is not None:
        error_message = str(error)

    return {
        "id": parse_job_uuid(metadata["id"]),
        "operation": metadata.get("operation"),
        "status": metadata.get("status"),
        "params": metadata.get("params") or {},
        "input_files": metadata.get("input_files") or {},
        "output_file": metadata.get("output_file"),
        "result_url": metadata.get("result_url"),
        "timings": metadata.get("timings") or {},
        "quality": metadata.get("quality") or {},
        "cpp_command": cpp.get("command"),
        "cpp_returncode": cpp.get("returncode"),
        "cpp_stdout": cpp.get("stdout"),
        "cpp_stderr": cpp.get("stderr"),
        "error_message": error_message,
        "created_at": parse_datetime(metadata.get("created_at")),
        "queued_at": parse_datetime(metadata.get("queued_at")),
        "started_at": parse_datetime(metadata.get("started_at")),
        "finished_at": parse_datetime(metadata.get("finished_at")),
    }


def upsert_job_from_metadata(metadata: dict[str, Any]) -> None:
    fields = metadata_to_job_fields(metadata)

    db = SessionLocal()

    try:
        job = db.get(Job, fields["id"])

        if job is None:
            job = Job(**fields)
            db.add(job)
        else:
            for key, value in fields.items():
                setattr(job, key, value)

        db.commit()

    except Exception:
        db.rollback()
        raise

    finally:
        db.close()


def datetime_to_iso(value: Optional[datetime]) -> Optional[str]:
    if value is None:
        return None

    return value.isoformat()


def job_to_dict(job: Job) -> dict[str, Any]:
    error = None

    if job.error_message:
        error = {
            "message": job.error_message,
            "stderr": job.cpp_stderr,
        }

    return {
        "id": job.id.hex,
        "operation": job.operation,
        "status": job.status,
        "params": job.params or {},
        "input_files": job.input_files or {},
        "output_file": job.output_file,
        "result_url": job.result_url,
        "created_at": datetime_to_iso(job.created_at),
        "queued_at": datetime_to_iso(job.queued_at),
        "started_at": datetime_to_iso(job.started_at),
        "finished_at": datetime_to_iso(job.finished_at),
        "timings": job.timings or {},
        "quality": job.quality or {},
        "cpp": {
            "command": job.cpp_command,
            "returncode": job.cpp_returncode,
            "stdout": job.cpp_stdout,
            "stderr": job.cpp_stderr,
        },
        "error": error,
    }


def list_jobs_from_db(
    limit: int = 100,
    status: Optional[str] = None,
    operation: Optional[str] = None,
) -> list[dict[str, Any]]:
    db = SessionLocal()

    try:
        safe_limit = max(1, min(limit, 500))

        statement = select(Job)

        if status is not None:
            statement = statement.where(Job.status == status)

        if operation is not None:
            statement = statement.where(Job.operation == operation)

        statement = (
            statement
            .order_by(desc(Job.created_at))
            .limit(safe_limit)
        )

        jobs = db.scalars(statement).all()

        return [job_to_dict(job) for job in jobs]

    finally:
        db.close()


def get_job_from_db(job_id: str) -> Optional[dict[str, Any]]:
    db = SessionLocal()

    try:
        try:
            parsed_job_id = parse_job_uuid(job_id)
        except ValueError:
            return None

        job = db.get(Job, parsed_job_id)

        if job is None:
            return None

        return job_to_dict(job)

    finally:
        db.close()