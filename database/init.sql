CREATE TABLE IF NOT EXISTS jobs (
    id UUID PRIMARY KEY,

    operation TEXT NOT NULL,
    status TEXT NOT NULL,

    params JSONB NOT NULL DEFAULT '{}',
    input_files JSONB NOT NULL DEFAULT '{}',
    output_file TEXT,
    result_url TEXT,

    timings JSONB NOT NULL DEFAULT '{}',
    quality JSONB NOT NULL DEFAULT '{}',

    cpp_command JSONB,
    cpp_returncode INTEGER,
    cpp_stdout TEXT,
    cpp_stderr TEXT,

    error_message TEXT,

    created_at TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    queued_at TIMESTAMPTZ,
    started_at TIMESTAMPTZ,
    finished_at TIMESTAMPTZ
);

CREATE INDEX IF NOT EXISTS idx_jobs_created_at
ON jobs(created_at);

CREATE INDEX IF NOT EXISTS idx_jobs_status
ON jobs(status);

CREATE INDEX IF NOT EXISTS idx_jobs_operation
ON jobs(operation);