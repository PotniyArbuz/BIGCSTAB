import uuid

from sqlalchemy import DateTime, Index, Integer, String, Text, func
from sqlalchemy.dialects.postgresql import JSONB, UUID
from sqlalchemy.orm import Mapped, mapped_column

from database import Base


class Job(Base):
    __tablename__ = "jobs"

    id: Mapped[uuid.UUID] = mapped_column(
        UUID(as_uuid=True),
        primary_key=True,
        default=uuid.uuid4,
    )

    operation: Mapped[str] = mapped_column(
        String,
        nullable=False,
    )

    status: Mapped[str] = mapped_column(
        String,
        nullable=False,
    )

    params: Mapped[dict] = mapped_column(
        JSONB,
        nullable=False,
        default=dict,
    )

    input_files: Mapped[dict] = mapped_column(
        JSONB,
        nullable=False,
        default=dict,
    )

    output_file: Mapped[str | None] = mapped_column(
        Text,
        nullable=True,
    )

    result_url: Mapped[str | None] = mapped_column(
        Text,
        nullable=True,
    )

    timings: Mapped[dict] = mapped_column(
        JSONB,
        nullable=False,
        default=dict,
    )

    quality: Mapped[dict] = mapped_column(
        JSONB,
        nullable=False,
        default=dict,
    )

    cpp_command: Mapped[list | None] = mapped_column(
        JSONB,
        nullable=True,
    )

    cpp_returncode: Mapped[int | None] = mapped_column(
        Integer,
        nullable=True,
    )

    cpp_stdout: Mapped[str | None] = mapped_column(
        Text,
        nullable=True,
    )

    cpp_stderr: Mapped[str | None] = mapped_column(
        Text,
        nullable=True,
    )

    error_message: Mapped[str | None] = mapped_column(
        Text,
        nullable=True,
    )

    created_at = mapped_column(
        DateTime(timezone=True),
        nullable=False,
        server_default=func.now(),
    )

    queued_at = mapped_column(
        DateTime(timezone=True),
        nullable=True,
    )

    started_at = mapped_column(
        DateTime(timezone=True),
        nullable=True,
    )

    finished_at = mapped_column(
        DateTime(timezone=True),
        nullable=True,
    )


Index("idx_jobs_created_at", Job.created_at)
Index("idx_jobs_status", Job.status)
Index("idx_jobs_operation", Job.operation)