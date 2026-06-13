from enum import Enum
from pathlib import Path
from typing import Any, Optional
from uuid import uuid4
from contextlib import asynccontextmanager

import json
import os
import re
import subprocess
import time
from datetime import datetime, timezone

from fastapi import BackgroundTasks, FastAPI, File, Form, HTTPException, Query, UploadFile
from fastapi.middleware.cors import CORSMiddleware
from fastapi.responses import FileResponse
from database import check_db_connection, init_db
from repositories import get_job_from_db, list_jobs_from_db, upsert_job_from_metadata


BACKEND_DIR = Path(__file__).resolve().parent
PROJECT_ROOT = BACKEND_DIR.parent
STORAGE_DIR = BACKEND_DIR / "storage" / "jobs"

DEFAULT_THREADS = 4
PROCESS_TIMEOUT_SECONDS = 1200

_env_exe = os.getenv("POISSON_EXE")
POISSON_EXE = Path(_env_exe).resolve() if _env_exe else PROJECT_ROOT / "poisson_editor.exe"


class TransformOperation(str, Enum):
    mirror_h = "mirror_h"
    mirror_v = "mirror_v"
    rotate_right = "rotate_right"
    rotate_left = "rotate_left"


class ColorOperation(str, Enum):
    brightness = "brightness"
    contrast = "contrast"
    gamma = "gamma"
    saturation = "saturation"
    temperature = "temperature"
    grayscale = "grayscale"
    invert = "invert"


class BlendMode(str, Enum):
    simple = "simple"
    poisson = "poisson"


COLOR_DEFAULT_VALUES = {
    ColorOperation.brightness.value: 30.0,
    ColorOperation.contrast.value: 1.25,
    ColorOperation.gamma.value: 0.8,
    ColorOperation.saturation.value: 1.5,
    ColorOperation.temperature.value: 25.0,
    ColorOperation.grayscale.value: 0.0,
    ColorOperation.invert.value: 0.0,
}


@asynccontextmanager
async def lifespan(app: FastAPI):
    init_db()
    yield

app = FastAPI(
    title="Poisson Image Editor API",
    description="Python FastAPI backend wrapper over C++ poisson_editor.exe",
    version="1.3.0",
    lifespan=lifespan,
)


app.add_middleware(
    CORSMiddleware,
    allow_origins=["*"],
    allow_credentials=True,
    allow_methods=["*"],
    allow_headers=["*"],
)


def now_iso() -> str:
    return datetime.now(timezone.utc).isoformat()


def create_job_dir() -> tuple[str, Path]:
    job_id = uuid4().hex
    job_dir = STORAGE_DIR / job_id
    job_dir.mkdir(parents=True, exist_ok=False)
    return job_id, job_dir


def path_relative_to_backend(path: Path) -> str:
    try:
        return str(path.resolve().relative_to(BACKEND_DIR.resolve())).replace("\\", "/")
    except ValueError:
        return str(path.resolve()).replace("\\", "/")
    
    
def resolve_stored_path(path_value: str) -> Path:
    path = Path(path_value)

    if path.is_absolute():
        return path

    return BACKEND_DIR / path

def save_job_metadata(metadata: dict[str, Any]) -> None:
    upsert_job_from_metadata(metadata)


def create_base_job_metadata(
    job_id: str,
    operation: str,
    params: dict[str, Any],
    input_files: dict[str, str],
    output_file: Optional[str],
    status: str = "processing",
) -> dict[str, Any]:
    return {
        "id": job_id,
        "operation": operation,
        "status": status,
        "params": params,
        "input_files": input_files,
        "output_file": output_file,
        "result_url": f"/api/jobs/{job_id}/result" if output_file else None,
        "created_at": now_iso(),
        "queued_at": None,
        "started_at": None,
        "finished_at": None,
        "timings": {
            "single_thread_time_ms": None,
            "parallel_time_ms": None,
            "speedup": None,
            "simple_time_ms": None,
            "poisson_time_ms": None,
            "poisson_single_thread_time_ms": None,
            "poisson_parallel_time_ms": None,
            "poisson_speedup": None,
            "inpaint_time_ms": None,
            "total_process_time_ms": None,
        },
        "quality": {
            "max_pixel_difference": None,
        },
        "cpp": {
            "command": None,
            "returncode": None,
            "stdout": None,
            "stderr": None,
        },
        "error": None,
    }


async def save_upload_file(upload: UploadFile, destination: Path) -> None:
    destination.parent.mkdir(parents=True, exist_ok=True)

    with destination.open("wb") as file:
        while True:
            chunk = await upload.read(1024 * 1024)

            if not chunk:
                break

            file.write(chunk)


def parse_float(pattern: str, text: str) -> Optional[float]:
    match = re.search(pattern, text)

    if not match:
        return None

    try:
        return float(match.group(1))
    except ValueError:
        return None


def parse_cpp_timings(stdout: str) -> dict[str, Optional[float]]:
    return {
        "single_thread_time_ms": parse_float(
            r"Single-thread time:\s*([0-9]+(?:\.[0-9]+)?)\s*ms",
            stdout,
        ),
        "parallel_time_ms": parse_float(
            r"Parallel time:\s*([0-9]+(?:\.[0-9]+)?)\s*ms",
            stdout,
        ),
        "speedup": parse_float(
            r"Speedup:\s*([0-9]+(?:\.[0-9]+)?)x",
            stdout,
        ),
        "simple_time_ms": parse_float(
            r"Simple time:\s*([0-9]+(?:\.[0-9]+)?)\s*ms",
            stdout,
        ),
        "poisson_time_ms": parse_float(
            r"Poisson time:\s*([0-9]+(?:\.[0-9]+)?)\s*ms",
            stdout,
        ),
        "poisson_single_thread_time_ms": parse_float(
            r"Poisson single-thread time:\s*([0-9]+(?:\.[0-9]+)?)\s*ms",
            stdout,
        ),
        "poisson_parallel_time_ms": parse_float(
            r"Poisson parallel time:\s*([0-9]+(?:\.[0-9]+)?)\s*ms",
            stdout,
        ),
        "poisson_speedup": parse_float(
            r"Poisson speedup:\s*([0-9]+(?:\.[0-9]+)?)x",
            stdout,
        ),
        "inpaint_time_ms": parse_float(
            r"Inpaint time:\s*([0-9]+(?:\.[0-9]+)?)\s*ms",
            stdout,
        ),
    }


def parse_cpp_quality(stdout: str) -> dict[str, Optional[float]]:
    return {
        "max_pixel_difference": parse_float(
            r"Max pixel difference:\s*([0-9]+(?:\.[0-9]+)?)",
            stdout,
        ),
    }


def run_cpp(args: list[object], cwd: Path) -> tuple[subprocess.CompletedProcess, list[str], float]:
    if not POISSON_EXE.exists():
        raise RuntimeError(f"poisson_editor.exe не найден по пути: {POISSON_EXE}")

    command = [str(POISSON_EXE)] + [str(arg) for arg in args]

    start = time.perf_counter()

    try:
        result = subprocess.run(
            command,
            cwd=str(cwd),
            capture_output=True,
            text=True,
            timeout=PROCESS_TIMEOUT_SECONDS,
            shell=False,
            encoding="utf-8",
            errors="replace",
        )
    except subprocess.TimeoutExpired:
        elapsed_ms = (time.perf_counter() - start) * 1000.0

        timeout_result = subprocess.CompletedProcess(
            args=command,
            returncode=-1,
            stdout="",
            stderr=f"C++ обработка превысила лимит {PROCESS_TIMEOUT_SECONDS} секунд",
        )

        return timeout_result, command, elapsed_ms

    elapsed_ms = (time.perf_counter() - start) * 1000.0

    return result, command, elapsed_ms


def update_job_after_cpp(
    metadata: dict[str, Any],
    result: subprocess.CompletedProcess,
    command: list[str],
    total_process_time_ms: float,
) -> dict[str, Any]:
    stdout = result.stdout or ""
    stderr = result.stderr or ""

    parsed_timings = parse_cpp_timings(stdout)
    parsed_quality = parse_cpp_quality(stdout)

    metadata["finished_at"] = now_iso()
    metadata["cpp"] = {
        "command": command,
        "returncode": result.returncode,
        "stdout": stdout,
        "stderr": stderr,
    }

    metadata["timings"].update(parsed_timings)
    metadata["timings"]["total_process_time_ms"] = total_process_time_ms
    metadata["quality"].update(parsed_quality)

    if result.returncode == 0:
        metadata["status"] = "done"
        metadata["error"] = None
    else:
        metadata["status"] = "failed"
        metadata["error"] = {
            "message": "C++ программа завершилась с ошибкой",
            "stderr": stderr,
        }

    save_job_metadata(metadata)

    return metadata


def mark_job_failed(metadata: dict[str, Any], message: str) -> None:
    metadata["status"] = "failed"
    metadata["finished_at"] = now_iso()
    metadata["error"] = {
        "message": message,
    }

    save_job_metadata(metadata)


def ensure_cpp_success(metadata: dict[str, Any]) -> None:
    if metadata["status"] != "done":
        raise HTTPException(
            status_code=500,
            detail={
                "message": "C++ программа завершилась с ошибкой",
                "job_id": metadata["id"],
                "job_url": f"/api/jobs/{metadata['id']}",
                "stderr": metadata["cpp"]["stderr"],
                "stdout": metadata["cpp"]["stdout"],
            },
        )


def ensure_output_exists(output_path: Path) -> None:
    if not output_path.exists():
        raise HTTPException(
            status_code=500,
            detail=f"C++ программа не создала output-файл: {output_path}",
        )


def png_response(output_path: Path, job_id: str, filename: str = "result.png") -> FileResponse:
    ensure_output_exists(output_path)

    return FileResponse(
        path=str(output_path),
        media_type="image/png",
        filename=filename,
        headers={"X-Job-Id": job_id},
    )


def resolve_color_value(operation: ColorOperation, value: Optional[float]) -> float:
    if value is not None:
        return value

    return COLOR_DEFAULT_VALUES[operation.value]


def run_job_and_return_png(
    job_dir: Path,
    metadata: dict[str, Any],
    cpp_args: list[object],
    output_path: Path,
    filename: str,
) -> FileResponse:
    metadata["status"] = "processing"
    metadata["started_at"] = now_iso()
    save_job_metadata(metadata)

    try:
        result, command, total_process_time_ms = run_cpp(cpp_args, cwd=job_dir)
    except Exception as error:
        mark_job_failed(metadata, str(error))
        raise HTTPException(
            status_code=500,
            detail={
                "message": str(error),
                "job_id": metadata["id"],
                "job_url": f"/api/jobs/{metadata['id']}",
            },
        )

    metadata = update_job_after_cpp(
        metadata=metadata,
        result=result,
        command=command,
        total_process_time_ms=total_process_time_ms,
    )

    ensure_cpp_success(metadata)

    return png_response(output_path, metadata["id"], filename=filename)


def process_job_in_background(
    job_dir: Path,
    metadata: dict[str, Any],
    cpp_args: list[object],
    output_path: Path,
) -> None:
    metadata["status"] = "processing"
    metadata["started_at"] = now_iso()
    save_job_metadata(metadata)

    try:
        result, command, total_process_time_ms = run_cpp(cpp_args, cwd=job_dir)

        metadata = update_job_after_cpp(
            metadata=metadata,
            result=result,
            command=command,
            total_process_time_ms=total_process_time_ms,
        )

        if metadata["status"] == "done" and not output_path.exists():
            mark_job_failed(
                metadata,
                f"C++ программа завершилась успешно, но output-файл не найден: {output_path}",
            )

    except Exception as error:
        mark_job_failed(metadata, str(error))


def async_job_response(metadata: dict[str, Any]) -> dict[str, Any]:
    job_id = metadata["id"]

    return {
        "job_id": job_id,
        "status": metadata["status"],
        "operation": metadata["operation"],
        "params": metadata["params"],
        "job_url": f"/api/jobs/{job_id}",
        "result_url": metadata["result_url"],
    }


def create_async_job(
    background_tasks: BackgroundTasks,
    job_dir: Path,
    metadata: dict[str, Any],
    cpp_args: list[object],
    output_path: Path,
) -> dict[str, Any]:
    metadata["status"] = "queued"
    metadata["queued_at"] = now_iso()
    save_job_metadata(metadata)

    background_tasks.add_task(
        process_job_in_background,
        job_dir,
        metadata,
        cpp_args,
        output_path,
    )

    return async_job_response(metadata)


@app.get("/")
def root():
    return {
        "service": "Poisson Image Editor API",
        "docs": "/docs",
        "health": "/health",
        "jobs": "/api/jobs",
        "sync_api_prefix": "/api",
        "async_api_prefix": "/api/jobs",
    }


@app.get("/api/db/health")
def db_health():
    try:
        is_connected = check_db_connection()

        return {
            "status": "ok" if is_connected else "error",
            "database": "postgresql",
            "connected": is_connected,
        }

    except Exception as error:
        raise HTTPException(
            status_code=500,
            detail={
                "status": "error",
                "database": "postgresql",
                "connected": False,
                "message": str(error),
            },
        )



@app.get("/health")
def health():
    return {
        "status": "ok",
        "cpp_exe": str(POISSON_EXE),
        "cpp_exe_exists": POISSON_EXE.exists(),
    }


@app.get("/api/capabilities")
def capabilities():
    return {
        "defaults": {
            "threads": DEFAULT_THREADS,
        },
        "sync_endpoints_return_png": {
            "transform": "/api/transform",
            "color": "/api/color",
            "cartoon": "/api/cartoon",
            "pixelate": "/api/pixelate",
            "swirl": "/api/swirl",
            "watermark": "/api/watermark",
            "inpaint": "/api/inpaint",
            "blend": "/api/blend",
        },
        "async_endpoints_return_job_id": {
            "transform": "/api/jobs/transform",
            "color": "/api/jobs/color",
            "cartoon": "/api/jobs/cartoon",
            "pixelate": "/api/jobs/pixelate",
            "swirl": "/api/jobs/swirl",
            "watermark": "/api/jobs/watermark",
            "inpaint": "/api/jobs/inpaint",
            "blend": "/api/jobs/blend",
        },
        "operations": {
            "transform": [operation.value for operation in TransformOperation],
            "color": {
                "brightness": {
                    "default_value": COLOR_DEFAULT_VALUES["brightness"],
                    "description": "Изменение яркости",
                },
                "contrast": {
                    "default_value": COLOR_DEFAULT_VALUES["contrast"],
                    "description": "Изменение контраста",
                },
                "gamma": {
                    "default_value": COLOR_DEFAULT_VALUES["gamma"],
                    "description": "Гамма-коррекция",
                },
                "saturation": {
                    "default_value": COLOR_DEFAULT_VALUES["saturation"],
                    "description": "Изменение насыщенности",
                },
                "temperature": {
                    "default_value": COLOR_DEFAULT_VALUES["temperature"],
                    "description": "Теплее/холоднее",
                },
                "grayscale": {
                    "default_value": COLOR_DEFAULT_VALUES["grayscale"],
                    "description": "Grayscale или тонирование, если ты поменял C++ код",
                },
                "invert": {
                    "default_value": COLOR_DEFAULT_VALUES["invert"],
                    "description": "Инверсия цветов",
                },
            },
            "blend": {
                "simple": "Обычная вставка без Poisson",
                "poisson": "Poisson: single-thread + parallel сравнение",
            },
        },
    }


@app.get("/api/jobs")
def list_jobs(
    status: Optional[str] = Query(None),
    operation: Optional[str] = Query(None),
    limit: int = Query(100, ge=1, le=500),
):
    jobs = list_jobs_from_db(
        limit=limit,
        status=status,
        operation=operation,
    )

    return {
        "count": len(jobs),
        "filters": {
            "status": status,
            "operation": operation,
            "limit": limit,
        },
        "jobs": jobs,
    }


@app.get("/api/jobs/{job_id}")
def get_job(job_id: str):
    job = get_job_from_db(job_id)

    if job is None:
        raise HTTPException(
            status_code=404,
            detail="Job не найден в PostgreSQL",
        )

    return job


@app.get("/api/jobs/{job_id}/result")
def get_job_result(job_id: str):
    metadata = get_job_from_db(job_id)

    if metadata is None:
        raise HTTPException(
            status_code=404,
            detail="Job не найден в PostgreSQL",
        )

    if metadata.get("status") != "done":
        raise HTTPException(
            status_code=409,
            detail={
                "message": "Результат пока недоступен, job не в статусе done",
                "status": metadata.get("status"),
                "error": metadata.get("error"),
            },
        )

    output_file = metadata.get("output_file")

    if not output_file:
        raise HTTPException(
            status_code=404,
            detail="У этой job нет output_file",
        )

    output_path = resolve_stored_path(output_file)

    filename = f"{metadata.get('operation', 'result')}_{job_id}.png"

    return png_response(output_path, job_id, filename=filename)


@app.post("/api/transform")
async def transform(
    image: UploadFile = File(...),
    operation: TransformOperation = Form(...),
    threads: int = Form(DEFAULT_THREADS),
):
    job_id, job_dir = create_job_dir()

    input_path = job_dir / "input.png"
    output_path = job_dir / "output.png"

    await save_upload_file(image, input_path)

    metadata = create_base_job_metadata(
        job_id=job_id,
        operation="transform",
        params={
            "operation": operation.value,
            "threads": threads,
        },
        input_files={
            "image": path_relative_to_backend(input_path),
        },
        output_file=path_relative_to_backend(output_path),
    )

    return run_job_and_return_png(
        job_dir=job_dir,
        metadata=metadata,
        cpp_args=[
            "transform",
            operation.value,
            threads,
            input_path,
            output_path,
        ],
        output_path=output_path,
        filename=f"transform_{operation.value}.png",
    )


@app.post("/api/color")
async def color(
    image: UploadFile = File(...),
    operation: ColorOperation = Form(...),
    threads: int = Form(DEFAULT_THREADS),
    value: Optional[float] = Form(None),
):
    job_id, job_dir = create_job_dir()

    input_path = job_dir / "input.png"
    output_path = job_dir / "output.png"

    await save_upload_file(image, input_path)

    final_value = resolve_color_value(operation, value)

    metadata = create_base_job_metadata(
        job_id=job_id,
        operation="color",
        params={
            "operation": operation.value,
            "threads": threads,
            "value": final_value,
            "value_was_default": value is None,
        },
        input_files={
            "image": path_relative_to_backend(input_path),
        },
        output_file=path_relative_to_backend(output_path),
    )

    return run_job_and_return_png(
        job_dir=job_dir,
        metadata=metadata,
        cpp_args=[
            "color",
            operation.value,
            threads,
            input_path,
            output_path,
            final_value,
        ],
        output_path=output_path,
        filename=f"color_{operation.value}.png",
    )


@app.post("/api/cartoon")
async def cartoon(
    image: UploadFile = File(...),
    threads: int = Form(DEFAULT_THREADS),
    color_levels: int = Form(8),
    blur_radius: int = Form(2),
    edge_threshold: float = Form(80.0),
):
    job_id, job_dir = create_job_dir()

    input_path = job_dir / "input.png"
    output_path = job_dir / "output.png"

    await save_upload_file(image, input_path)

    metadata = create_base_job_metadata(
        job_id=job_id,
        operation="cartoon",
        params={
            "threads": threads,
            "color_levels": color_levels,
            "blur_radius": blur_radius,
            "edge_threshold": edge_threshold,
        },
        input_files={
            "image": path_relative_to_backend(input_path),
        },
        output_file=path_relative_to_backend(output_path),
    )

    return run_job_and_return_png(
        job_dir=job_dir,
        metadata=metadata,
        cpp_args=[
            "cartoon",
            threads,
            input_path,
            output_path,
            color_levels,
            blur_radius,
            edge_threshold,
        ],
        output_path=output_path,
        filename="cartoon.png",
    )


@app.post("/api/pixelate")
async def pixelate(
    image: UploadFile = File(...),
    threads: int = Form(DEFAULT_THREADS),
    block_size: int = Form(16),
):
    job_id, job_dir = create_job_dir()

    input_path = job_dir / "input.png"
    output_path = job_dir / "output.png"

    await save_upload_file(image, input_path)

    metadata = create_base_job_metadata(
        job_id=job_id,
        operation="pixelate",
        params={
            "threads": threads,
            "block_size": block_size,
        },
        input_files={
            "image": path_relative_to_backend(input_path),
        },
        output_file=path_relative_to_backend(output_path),
    )

    return run_job_and_return_png(
        job_dir=job_dir,
        metadata=metadata,
        cpp_args=[
            "pixelate",
            threads,
            input_path,
            output_path,
            block_size,
        ],
        output_path=output_path,
        filename="pixelate.png",
    )


@app.post("/api/swirl")
async def swirl(
    image: UploadFile = File(...),
    threads: int = Form(DEFAULT_THREADS),
    strength: float = Form(2.5),
):
    job_id, job_dir = create_job_dir()

    input_path = job_dir / "input.png"
    output_path = job_dir / "output.png"

    await save_upload_file(image, input_path)

    metadata = create_base_job_metadata(
        job_id=job_id,
        operation="swirl",
        params={
            "threads": threads,
            "strength": strength,
        },
        input_files={
            "image": path_relative_to_backend(input_path),
        },
        output_file=path_relative_to_backend(output_path),
    )

    return run_job_and_return_png(
        job_dir=job_dir,
        metadata=metadata,
        cpp_args=[
            "swirl",
            threads,
            input_path,
            output_path,
            strength,
        ],
        output_path=output_path,
        filename="swirl.png",
    )


@app.post("/api/watermark")
async def watermark(
    image: UploadFile = File(...),
    watermark: UploadFile = File(...),
    threads: int = Form(DEFAULT_THREADS),
    x: int = Form(0),
    y: int = Form(0),
    opacity: float = Form(0.25),
):
    job_id, job_dir = create_job_dir()

    input_path = job_dir / "input.png"
    watermark_path = job_dir / "watermark.png"
    output_path = job_dir / "output.png"

    await save_upload_file(image, input_path)
    await save_upload_file(watermark, watermark_path)

    metadata = create_base_job_metadata(
        job_id=job_id,
        operation="watermark",
        params={
            "threads": threads,
            "x": x,
            "y": y,
            "opacity": opacity,
        },
        input_files={
            "image": path_relative_to_backend(input_path),
            "watermark": path_relative_to_backend(watermark_path),
        },
        output_file=path_relative_to_backend(output_path),
    )

    return run_job_and_return_png(
        job_dir=job_dir,
        metadata=metadata,
        cpp_args=[
            "watermark",
            threads,
            input_path,
            watermark_path,
            output_path,
            x,
            y,
            opacity,
        ],
        output_path=output_path,
        filename="watermark.png",
    )


@app.post("/api/inpaint")
async def inpaint(
    image: UploadFile = File(...),
    mask: UploadFile = File(...),
    threads: int = Form(DEFAULT_THREADS),
):
    job_id, job_dir = create_job_dir()

    input_path = job_dir / "input.png"
    mask_path = job_dir / "mask.png"
    output_path = job_dir / "output.png"

    await save_upload_file(image, input_path)
    await save_upload_file(mask, mask_path)

    metadata = create_base_job_metadata(
        job_id=job_id,
        operation="inpaint",
        params={
            "threads": threads,
        },
        input_files={
            "image": path_relative_to_backend(input_path),
            "mask": path_relative_to_backend(mask_path),
        },
        output_file=path_relative_to_backend(output_path),
    )

    return run_job_and_return_png(
        job_dir=job_dir,
        metadata=metadata,
        cpp_args=[
            "inpaint",
            threads,
            input_path,
            mask_path,
            output_path,
        ],
        output_path=output_path,
        filename="inpaint.png",
    )


@app.post("/api/blend")
async def blend(
    source: UploadFile = File(...),
    target: UploadFile = File(...),
    mask: UploadFile = File(...),
    threads: int = Form(DEFAULT_THREADS),
    offset_x: int = Form(0),
    offset_y: int = Form(0),
    mode: BlendMode = Form(BlendMode.poisson),
):
    job_id, job_dir = create_job_dir()

    source_path = job_dir / "source.png"
    target_path = job_dir / "target.png"
    mask_path = job_dir / "mask.png"
    output_path = job_dir / "output.png"

    await save_upload_file(source, source_path)
    await save_upload_file(target, target_path)
    await save_upload_file(mask, mask_path)

    metadata = create_base_job_metadata(
        job_id=job_id,
        operation="blend",
        params={
            "mode": mode.value,
            "threads": threads,
            "offset_x": offset_x,
            "offset_y": offset_y,
        },
        input_files={
            "source": path_relative_to_backend(source_path),
            "target": path_relative_to_backend(target_path),
            "mask": path_relative_to_backend(mask_path),
        },
        output_file=path_relative_to_backend(output_path),
    )

    if mode == BlendMode.simple:
        filename = "blend_simple.png"
    else:
        filename = "blend_poisson.png"

    return run_job_and_return_png(
        job_dir=job_dir,
        metadata=metadata,
        cpp_args=[
            "blend",
            mode.value,
            threads,
            source_path,
            target_path,
            mask_path,
            output_path,
            offset_x,
            offset_y,
        ],
        output_path=output_path,
        filename=filename,
    )


@app.post("/api/jobs/transform")
async def create_transform_job(
    background_tasks: BackgroundTasks,
    image: UploadFile = File(...),
    operation: TransformOperation = Form(...),
    threads: int = Form(DEFAULT_THREADS),
):
    job_id, job_dir = create_job_dir()

    input_path = job_dir / "input.png"
    output_path = job_dir / "output.png"

    await save_upload_file(image, input_path)

    metadata = create_base_job_metadata(
        job_id=job_id,
        operation="transform",
        params={
            "operation": operation.value,
            "threads": threads,
            "async": True,
        },
        input_files={
            "image": path_relative_to_backend(input_path),
        },
        output_file=path_relative_to_backend(output_path),
        status="queued",
    )

    return create_async_job(
        background_tasks=background_tasks,
        job_dir=job_dir,
        metadata=metadata,
        cpp_args=[
            "transform",
            operation.value,
            threads,
            input_path,
            output_path,
        ],
        output_path=output_path,
    )


@app.post("/api/jobs/color")
async def create_color_job(
    background_tasks: BackgroundTasks,
    image: UploadFile = File(...),
    operation: ColorOperation = Form(...),
    threads: int = Form(DEFAULT_THREADS),
    value: Optional[float] = Form(None),
):
    job_id, job_dir = create_job_dir()

    input_path = job_dir / "input.png"
    output_path = job_dir / "output.png"

    await save_upload_file(image, input_path)

    final_value = resolve_color_value(operation, value)

    metadata = create_base_job_metadata(
        job_id=job_id,
        operation="color",
        params={
            "operation": operation.value,
            "threads": threads,
            "value": final_value,
            "value_was_default": value is None,
            "async": True,
        },
        input_files={
            "image": path_relative_to_backend(input_path),
        },
        output_file=path_relative_to_backend(output_path),
        status="queued",
    )

    return create_async_job(
        background_tasks=background_tasks,
        job_dir=job_dir,
        metadata=metadata,
        cpp_args=[
            "color",
            operation.value,
            threads,
            input_path,
            output_path,
            final_value,
        ],
        output_path=output_path,
    )


@app.post("/api/jobs/cartoon")
async def create_cartoon_job(
    background_tasks: BackgroundTasks,
    image: UploadFile = File(...),
    threads: int = Form(DEFAULT_THREADS),
    color_levels: int = Form(8),
    blur_radius: int = Form(2),
    edge_threshold: float = Form(80.0),
):
    job_id, job_dir = create_job_dir()

    input_path = job_dir / "input.png"
    output_path = job_dir / "output.png"

    await save_upload_file(image, input_path)

    metadata = create_base_job_metadata(
        job_id=job_id,
        operation="cartoon",
        params={
            "threads": threads,
            "color_levels": color_levels,
            "blur_radius": blur_radius,
            "edge_threshold": edge_threshold,
            "async": True,
        },
        input_files={
            "image": path_relative_to_backend(input_path),
        },
        output_file=path_relative_to_backend(output_path),
        status="queued",
    )

    return create_async_job(
        background_tasks=background_tasks,
        job_dir=job_dir,
        metadata=metadata,
        cpp_args=[
            "cartoon",
            threads,
            input_path,
            output_path,
            color_levels,
            blur_radius,
            edge_threshold,
        ],
        output_path=output_path,
    )


@app.post("/api/jobs/pixelate")
async def create_pixelate_job(
    background_tasks: BackgroundTasks,
    image: UploadFile = File(...),
    threads: int = Form(DEFAULT_THREADS),
    block_size: int = Form(16),
):
    job_id, job_dir = create_job_dir()

    input_path = job_dir / "input.png"
    output_path = job_dir / "output.png"

    await save_upload_file(image, input_path)

    metadata = create_base_job_metadata(
        job_id=job_id,
        operation="pixelate",
        params={
            "threads": threads,
            "block_size": block_size,
            "async": True,
        },
        input_files={
            "image": path_relative_to_backend(input_path),
        },
        output_file=path_relative_to_backend(output_path),
        status="queued",
    )

    return create_async_job(
        background_tasks=background_tasks,
        job_dir=job_dir,
        metadata=metadata,
        cpp_args=[
            "pixelate",
            threads,
            input_path,
            output_path,
            block_size,
        ],
        output_path=output_path,
    )


@app.post("/api/jobs/swirl")
async def create_swirl_job(
    background_tasks: BackgroundTasks,
    image: UploadFile = File(...),
    threads: int = Form(DEFAULT_THREADS),
    strength: float = Form(2.5),
):
    job_id, job_dir = create_job_dir()

    input_path = job_dir / "input.png"
    output_path = job_dir / "output.png"

    await save_upload_file(image, input_path)

    metadata = create_base_job_metadata(
        job_id=job_id,
        operation="swirl",
        params={
            "threads": threads,
            "strength": strength,
            "async": True,
        },
        input_files={
            "image": path_relative_to_backend(input_path),
        },
        output_file=path_relative_to_backend(output_path),
        status="queued",
    )

    return create_async_job(
        background_tasks=background_tasks,
        job_dir=job_dir,
        metadata=metadata,
        cpp_args=[
            "swirl",
            threads,
            input_path,
            output_path,
            strength,
        ],
        output_path=output_path,
    )


@app.post("/api/jobs/watermark")
async def create_watermark_job(
    background_tasks: BackgroundTasks,
    image: UploadFile = File(...),
    watermark: UploadFile = File(...),
    threads: int = Form(DEFAULT_THREADS),
    x: int = Form(0),
    y: int = Form(0),
    opacity: float = Form(0.25),
):
    job_id, job_dir = create_job_dir()

    input_path = job_dir / "input.png"
    watermark_path = job_dir / "watermark.png"
    output_path = job_dir / "output.png"

    await save_upload_file(image, input_path)
    await save_upload_file(watermark, watermark_path)

    metadata = create_base_job_metadata(
        job_id=job_id,
        operation="watermark",
        params={
            "threads": threads,
            "x": x,
            "y": y,
            "opacity": opacity,
            "async": True,
        },
        input_files={
            "image": path_relative_to_backend(input_path),
            "watermark": path_relative_to_backend(watermark_path),
        },
        output_file=path_relative_to_backend(output_path),
        status="queued",
    )

    return create_async_job(
        background_tasks=background_tasks,
        job_dir=job_dir,
        metadata=metadata,
        cpp_args=[
            "watermark",
            threads,
            input_path,
            watermark_path,
            output_path,
            x,
            y,
            opacity,
        ],
        output_path=output_path,
    )


@app.post("/api/jobs/inpaint")
async def create_inpaint_job(
    background_tasks: BackgroundTasks,
    image: UploadFile = File(...),
    mask: UploadFile = File(...),
    threads: int = Form(DEFAULT_THREADS),
):
    job_id, job_dir = create_job_dir()

    input_path = job_dir / "input.png"
    mask_path = job_dir / "mask.png"
    output_path = job_dir / "output.png"

    await save_upload_file(image, input_path)
    await save_upload_file(mask, mask_path)

    metadata = create_base_job_metadata(
        job_id=job_id,
        operation="inpaint",
        params={
            "threads": threads,
            "async": True,
        },
        input_files={
            "image": path_relative_to_backend(input_path),
            "mask": path_relative_to_backend(mask_path),
        },
        output_file=path_relative_to_backend(output_path),
        status="queued",
    )

    return create_async_job(
        background_tasks=background_tasks,
        job_dir=job_dir,
        metadata=metadata,
        cpp_args=[
            "inpaint",
            threads,
            input_path,
            mask_path,
            output_path,
        ],
        output_path=output_path,
    )


@app.post("/api/jobs/blend")
async def create_blend_job(
    background_tasks: BackgroundTasks,
    source: UploadFile = File(...),
    target: UploadFile = File(...),
    mask: UploadFile = File(...),
    threads: int = Form(DEFAULT_THREADS),
    offset_x: int = Form(0),
    offset_y: int = Form(0),
    mode: BlendMode = Form(BlendMode.poisson),
):
    job_id, job_dir = create_job_dir()

    source_path = job_dir / "source.png"
    target_path = job_dir / "target.png"
    mask_path = job_dir / "mask.png"
    output_path = job_dir / "output.png"

    await save_upload_file(source, source_path)
    await save_upload_file(target, target_path)
    await save_upload_file(mask, mask_path)

    metadata = create_base_job_metadata(
        job_id=job_id,
        operation="blend",
        params={
            "mode": mode.value,
            "threads": threads,
            "offset_x": offset_x,
            "offset_y": offset_y,
            "async": True,
        },
        input_files={
            "source": path_relative_to_backend(source_path),
            "target": path_relative_to_backend(target_path),
            "mask": path_relative_to_backend(mask_path),
        },
        output_file=path_relative_to_backend(output_path),
        status="queued",
    )

    return create_async_job(
        background_tasks=background_tasks,
        job_dir=job_dir,
        metadata=metadata,
        cpp_args=[
            "blend",
            mode.value,
            threads,
            source_path,
            target_path,
            mask_path,
            output_path,
            offset_x,
            offset_y,
        ],
        output_path=output_path,
    )