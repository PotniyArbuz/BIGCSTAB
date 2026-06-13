import { useCallback, useEffect, useMemo, useState } from "react";
import type { SyntheticEvent } from "react";

const API_BASE = import.meta.env.VITE_API_BASE ?? "http://127.0.0.1:8000";

const operationItems = [
  { id: "pixelate", title: "Pixelate", subtitle: "Blocky pixel-art effect" },
  { id: "color", title: "Color", subtitle: "Brightness, gamma, contrast" },
  { id: "swirl", title: "Swirl", subtitle: "Radial distortion" },
  { id: "cartoon", title: "Cartoon", subtitle: "Posterized comic effect" },
  { id: "transform", title: "Transform", subtitle: "Rotate and mirror" },
  { id: "watermark", title: "Watermark", subtitle: "Overlay logo/image" },
  { id: "inpaint", title: "Inpaint", subtitle: "Remove masked area" },
  { id: "blend", title: "Blend", subtitle: "Simple or Poisson blend" },
] as const;

type Operation = (typeof operationItems)[number]["id"];

type JobStatus = "queued" | "processing" | "done" | "failed";

type Job = {
  id: string;
  operation: string;
  status: JobStatus;
  params: Record<string, unknown>;
  timings?: Record<string, number | null>;
  quality?: Record<string, number | null>;
  result_url?: string | null;
  error?: {
    message?: string;
    stderr?: string;
  } | null;
  created_at?: string | null;
  started_at?: string | null;
  finished_at?: string | null;
};

type JobsResponse = {
  count: number;
  jobs: Job[];
};

type HealthState = {
  api: boolean | null;
  db: boolean | null;
};

function PreviewImage({ file, label }: { file: File | null; label: string }) {
  const url = useMemo(() => {
    if (!file) {
      return null;
    }

    return URL.createObjectURL(file);
  }, [file]);

  useEffect(() => {
    return () => {
      if (url) {
        URL.revokeObjectURL(url);
      }
    };
  }, [url]);

  if (!file || !url) {
    return (
      <div className="preview-placeholder">
        <span>{label}</span>
        <small>Файл не выбран</small>
      </div>
    );
  }

  return (
    <div className="preview-box">
      <img src={url} alt={label} />
      <div className="preview-caption">
        <span>{label}</span>
        <small>{file.name}</small>
      </div>
    </div>
  );
}

function formatNumber(value: unknown) {
  if (typeof value !== "number") {
    return String(value);
  }

  return value.toFixed(2);
}

function formatDate(value?: string | null) {
  if (!value) {
    return "—";
  }

  try {
    return new Date(value).toLocaleString();
  } catch {
    return value;
  }
}

function statusClass(status?: string) {
  if (status === "done") return "status done";
  if (status === "failed") return "status failed";
  if (status === "processing") return "status processing";
  return "status queued";
}

async function readError(response: Response) {
  try {
    const body = await response.json();

    return typeof body.detail === "string"
      ? body.detail
      : JSON.stringify(body.detail ?? body);
  } catch {
    return `${response.status} ${response.statusText}`;
  }
}

export default function App() {
  const [operation, setOperation] = useState<Operation>("pixelate");

  const [threads, setThreads] = useState(4);

  const [imageFile, setImageFile] = useState<File | null>(null);
  const [watermarkFile, setWatermarkFile] = useState<File | null>(null);
  const [maskFile, setMaskFile] = useState<File | null>(null);
  const [sourceFile, setSourceFile] = useState<File | null>(null);
  const [targetFile, setTargetFile] = useState<File | null>(null);
  const [blendMaskFile, setBlendMaskFile] = useState<File | null>(null);

  const [pixelBlockSize, setPixelBlockSize] = useState(16);
  const [swirlStrength, setSwirlStrength] = useState(2.5);

  const [colorOperation, setColorOperation] = useState("gamma");
  const [colorValue, setColorValue] = useState("0.8");

  const [transformOperation, setTransformOperation] = useState("rotate_right");

  const [cartoonLevels, setCartoonLevels] = useState(8);
  const [cartoonBlur, setCartoonBlur] = useState(2);
  const [cartoonEdge, setCartoonEdge] = useState(80);

  const [watermarkX, setWatermarkX] = useState(0);
  const [watermarkY, setWatermarkY] = useState(0);
  const [watermarkOpacity, setWatermarkOpacity] = useState(0.25);

  const [blendMode, setBlendMode] = useState("poisson");
  const [blendOffsetX, setBlendOffsetX] = useState(0);
  const [blendOffsetY, setBlendOffsetY] = useState(0);

  const [currentJob, setCurrentJob] = useState<Job | null>(null);
  const [pollJobId, setPollJobId] = useState<string | null>(null);
  const [jobs, setJobs] = useState<Job[]>([]);
  const [health, setHealth] = useState<HealthState>({ api: null, db: null });

  const [isSubmitting, setIsSubmitting] = useState(false);
  const [errorText, setErrorText] = useState<string | null>(null);

  const selectedOperation = useMemo(
    () => operationItems.find((item) => item.id === operation),
    [operation]
  );

  const refreshHealth = useCallback(async () => {
    try {
      const apiResponse = await fetch(`${API_BASE}/health`);
      const dbResponse = await fetch(`${API_BASE}/api/db/health`);

      setHealth({
        api: apiResponse.ok,
        db: dbResponse.ok,
      });
    } catch {
      setHealth({
        api: false,
        db: false,
      });
    }
  }, []);

  const refreshJobs = useCallback(async () => {
    const response = await fetch(`${API_BASE}/api/jobs?limit=20`);

    if (!response.ok) {
      throw new Error(await readError(response));
    }

    const data = (await response.json()) as JobsResponse;
    setJobs(data.jobs ?? []);
  }, []);

  const fetchJob = useCallback(async (jobId: string) => {
    const response = await fetch(`${API_BASE}/api/jobs/${jobId}`);

    if (!response.ok) {
      throw new Error(await readError(response));
    }

    return (await response.json()) as Job;
  }, []);

  useEffect(() => {
    const timer = window.setTimeout(() => {
      void refreshHealth();
      void refreshJobs().catch(() => { });
    }, 0);

    return () => {
      window.clearTimeout(timer);
    };
  }, [refreshHealth, refreshJobs]);

  useEffect(() => {
    if (pollJobId === null) {
      return;
    }

    const jobId: string = pollJobId;
    let cancelled = false;

    async function load() {
      try {
        const job = await fetchJob(jobId);

        if (cancelled) {
          return;
        }

        setCurrentJob(job);
        void refreshJobs().catch(() => { });

        if (job.status === "done" || job.status === "failed") {
          setPollJobId(null);
        }
      } catch (error) {
        if (cancelled) {
          return;
        }

        setErrorText(error instanceof Error ? error.message : String(error));
      }
    }

    void load();

    const timer = window.setInterval(() => {
      void load();
    }, 1000);

    return () => {
      cancelled = true;
      window.clearInterval(timer);
    };
  }, [pollJobId, fetchJob, refreshJobs]);

  function requireFile(file: File | null, name: string): File {
    if (!file) {
      throw new Error(`Нужно выбрать файл: ${name}`);
    }

    return file;
  }

  function appendCommon(formData: FormData) {
    formData.append("threads", String(threads));
  }

  async function handleSubmit(event: SyntheticEvent<HTMLFormElement>) {
    event.preventDefault();

    setErrorText(null);
    setIsSubmitting(true);

    try {
      const formData = new FormData();
      appendCommon(formData);

      if (operation === "pixelate") {
        formData.append("image", requireFile(imageFile, "image"));
        formData.append("block_size", String(pixelBlockSize));
      }

      if (operation === "color") {
        formData.append("image", requireFile(imageFile, "image"));
        formData.append("operation", colorOperation);

        if (colorValue.trim().length > 0) {
          formData.append("value", colorValue);
        }
      }

      if (operation === "swirl") {
        formData.append("image", requireFile(imageFile, "image"));
        formData.append("strength", String(swirlStrength));
      }

      if (operation === "cartoon") {
        formData.append("image", requireFile(imageFile, "image"));
        formData.append("color_levels", String(cartoonLevels));
        formData.append("blur_radius", String(cartoonBlur));
        formData.append("edge_threshold", String(cartoonEdge));
      }

      if (operation === "transform") {
        formData.append("image", requireFile(imageFile, "image"));
        formData.append("operation", transformOperation);
      }

      if (operation === "watermark") {
        formData.append("image", requireFile(imageFile, "image"));
        formData.append("watermark", requireFile(watermarkFile, "watermark"));
        formData.append("x", String(watermarkX));
        formData.append("y", String(watermarkY));
        formData.append("opacity", String(watermarkOpacity));
      }

      if (operation === "inpaint") {
        formData.append("image", requireFile(imageFile, "image"));
        formData.append("mask", requireFile(maskFile, "mask"));
      }

      if (operation === "blend") {
        formData.append("source", requireFile(sourceFile, "source"));
        formData.append("target", requireFile(targetFile, "target"));
        formData.append("mask", requireFile(blendMaskFile, "blend mask"));
        formData.append("mode", blendMode);
        formData.append("offset_x", String(blendOffsetX));
        formData.append("offset_y", String(blendOffsetY));
      }

      const response = await fetch(`${API_BASE}/api/jobs/${operation}`, {
        method: "POST",
        body: formData,
      });

      if (!response.ok) {
        throw new Error(await readError(response));
      }

      const data = await response.json();

      setCurrentJob({
        id: data.job_id,
        operation: data.operation,
        status: data.status,
        params: data.params ?? {},
      });

      setPollJobId(data.job_id);
      await refreshJobs();
    } catch (error) {
      setErrorText(error instanceof Error ? error.message : String(error));
    } finally {
      setIsSubmitting(false);
    }
  }

  const resultUrl =
    currentJob?.status === "done"
      ? `${API_BASE}/api/jobs/${currentJob.id}/result?job=${currentJob.id}`
      : null;

  return (
    <main className="app-shell">
      <section className="hero">
        <div>
          <div className="eyebrow">C++ Core · FastAPI · PostgreSQL</div>
          <h1>Image Processing Studio</h1>
          <p>
            Стильный web-интерфейс поверх твоего C++ image editor. Загружай
            изображения, запускай async jobs, смотри статусы, speedup и результат.
          </p>
        </div>

        <div className="health-card">
          <div className="health-row">
            <span>API</span>
            <b className={health.api ? "online" : "offline"}>
              {health.api === null ? "checking" : health.api ? "online" : "offline"}
            </b>
          </div>

          <div className="health-row">
            <span>PostgreSQL</span>
            <b className={health.db ? "online" : "offline"}>
              {health.db === null ? "checking" : health.db ? "online" : "offline"}
            </b>
          </div>

          <button className="ghost-button" onClick={refreshHealth}>
            Refresh health
          </button>
        </div>
      </section>

      <section className="workspace">
        <aside className="sidebar card">
          <div className="section-title">Operations</div>

          <div className="operation-list">
            {operationItems.map((item) => (
              <button
                key={item.id}
                className={item.id === operation ? "operation active" : "operation"}
                onClick={() => setOperation(item.id)}
              >
                <span>{item.title}</span>
                <small>{item.subtitle}</small>
              </button>
            ))}
          </div>
        </aside>

        <section className="main-panel">
          <form className="card control-card" onSubmit={handleSubmit}>
            <div className="panel-header">
              <div>
                <div className="section-title">Run job</div>
                <h2>{selectedOperation?.title}</h2>
              </div>

              <label className="mini-field">
                Threads
                <input
                  type="number"
                  min={1}
                  value={threads}
                  onChange={(event) => setThreads(Number(event.target.value))}
                />
              </label>
            </div>

            {operation !== "blend" && (
              <div className="file-grid">
                <label className="file-picker">
                  <span>Main image</span>
                  <input
                    type="file"
                    accept="image/*"
                    onChange={(event) =>
                      setImageFile(event.target.files?.[0] ?? null)
                    }
                  />
                </label>

                {operation === "watermark" && (
                  <label className="file-picker">
                    <span>Watermark image</span>
                    <input
                      type="file"
                      accept="image/*"
                      onChange={(event) =>
                        setWatermarkFile(event.target.files?.[0] ?? null)
                      }
                    />
                  </label>
                )}

                {operation === "inpaint" && (
                  <label className="file-picker">
                    <span>Mask image</span>
                    <input
                      type="file"
                      accept="image/*"
                      onChange={(event) =>
                        setMaskFile(event.target.files?.[0] ?? null)
                      }
                    />
                  </label>
                )}
              </div>
            )}

            {operation === "blend" && (
              <div className="file-grid three">
                <label className="file-picker">
                  <span>Source</span>
                  <input
                    type="file"
                    accept="image/*"
                    onChange={(event) =>
                      setSourceFile(event.target.files?.[0] ?? null)
                    }
                  />
                </label>

                <label className="file-picker">
                  <span>Target</span>
                  <input
                    type="file"
                    accept="image/*"
                    onChange={(event) =>
                      setTargetFile(event.target.files?.[0] ?? null)
                    }
                  />
                </label>

                <label className="file-picker">
                  <span>Mask</span>
                  <input
                    type="file"
                    accept="image/*"
                    onChange={(event) =>
                      setBlendMaskFile(event.target.files?.[0] ?? null)
                    }
                  />
                </label>
              </div>
            )}

            <div className="params-grid">
              {operation === "pixelate" && (
                <label>
                  Block size
                  <input
                    type="number"
                    min={1}
                    value={pixelBlockSize}
                    onChange={(event) =>
                      setPixelBlockSize(Number(event.target.value))
                    }
                  />
                </label>
              )}

              {operation === "swirl" && (
                <label>
                  Strength
                  <input
                    type="number"
                    step="0.1"
                    value={swirlStrength}
                    onChange={(event) =>
                      setSwirlStrength(Number(event.target.value))
                    }
                  />
                </label>
              )}

              {operation === "color" && (
                <>
                  <label>
                    Color operation
                    <select
                      value={colorOperation}
                      onChange={(event) => setColorOperation(event.target.value)}
                    >
                      <option value="brightness">brightness</option>
                      <option value="contrast">contrast</option>
                      <option value="gamma">gamma</option>
                      <option value="saturation">saturation</option>
                      <option value="temperature">temperature</option>
                      <option value="grayscale">grayscale</option>
                      <option value="invert">invert</option>
                    </select>
                  </label>

                  <label>
                    Value
                    <input
                      value={colorValue}
                      onChange={(event) => setColorValue(event.target.value)}
                      placeholder="Можно оставить пустым"
                    />
                  </label>
                </>
              )}

              {operation === "transform" && (
                <label>
                  Transform operation
                  <select
                    value={transformOperation}
                    onChange={(event) =>
                      setTransformOperation(event.target.value)
                    }
                  >
                    <option value="mirror_h">mirror_h</option>
                    <option value="mirror_v">mirror_v</option>
                    <option value="rotate_right">rotate_right</option>
                    <option value="rotate_left">rotate_left</option>
                  </select>
                </label>
              )}

              {operation === "cartoon" && (
                <>
                  <label>
                    Color levels
                    <input
                      type="number"
                      min={2}
                      value={cartoonLevels}
                      onChange={(event) =>
                        setCartoonLevels(Number(event.target.value))
                      }
                    />
                  </label>

                  <label>
                    Blur radius
                    <input
                      type="number"
                      min={0}
                      value={cartoonBlur}
                      onChange={(event) =>
                        setCartoonBlur(Number(event.target.value))
                      }
                    />
                  </label>

                  <label>
                    Edge threshold
                    <input
                      type="number"
                      value={cartoonEdge}
                      onChange={(event) =>
                        setCartoonEdge(Number(event.target.value))
                      }
                    />
                  </label>
                </>
              )}

              {operation === "watermark" && (
                <>
                  <label>
                    X
                    <input
                      type="number"
                      value={watermarkX}
                      onChange={(event) =>
                        setWatermarkX(Number(event.target.value))
                      }
                    />
                  </label>

                  <label>
                    Y
                    <input
                      type="number"
                      value={watermarkY}
                      onChange={(event) =>
                        setWatermarkY(Number(event.target.value))
                      }
                    />
                  </label>

                  <label>
                    Opacity
                    <input
                      type="number"
                      step="0.05"
                      min={0}
                      max={1}
                      value={watermarkOpacity}
                      onChange={(event) =>
                        setWatermarkOpacity(Number(event.target.value))
                      }
                    />
                  </label>
                </>
              )}

              {operation === "blend" && (
                <>
                  <label>
                    Blend mode
                    <select
                      value={blendMode}
                      onChange={(event) => setBlendMode(event.target.value)}
                    >
                      <option value="poisson">poisson</option>
                      <option value="simple">simple</option>
                    </select>
                  </label>

                  <label>
                    Offset X
                    <input
                      type="number"
                      value={blendOffsetX}
                      onChange={(event) =>
                        setBlendOffsetX(Number(event.target.value))
                      }
                    />
                  </label>

                  <label>
                    Offset Y
                    <input
                      type="number"
                      value={blendOffsetY}
                      onChange={(event) =>
                        setBlendOffsetY(Number(event.target.value))
                      }
                    />
                  </label>
                </>
              )}
            </div>

            {errorText && <div className="error-box">{errorText}</div>}

            <button className="primary-button" disabled={isSubmitting}>
              {isSubmitting ? "Creating job..." : "Run async job"}
            </button>
          </form>

          <section className="preview-grid">
            <div className="card">
              <div className="section-title">Input preview</div>

              {operation === "blend" ? (
                <div className="triple-preview">
                  <PreviewImage file={sourceFile} label="Source" />
                  <PreviewImage file={targetFile} label="Target" />
                  <PreviewImage file={blendMaskFile} label="Mask" />
                </div>
              ) : (
                <div className="triple-preview">
                  <PreviewImage file={imageFile} label="Image" />

                  {operation === "watermark" && (
                    <PreviewImage file={watermarkFile} label="Watermark" />
                  )}

                  {operation === "inpaint" && (
                    <PreviewImage file={maskFile} label="Mask" />
                  )}
                </div>
              )}
            </div>

            <div className="card result-card">
              <div className="section-title">Result</div>

              {!currentJob && (
                <div className="result-empty">
                  Запусти job, и здесь появится статус и результат.
                </div>
              )}

              {currentJob && (
                <>
                  <div className="job-summary">
                    <div>
                      <small>Current job</small>
                      <strong>{currentJob.id}</strong>
                    </div>

                    <span className={statusClass(currentJob.status)}>
                      {currentJob.status}
                    </span>
                  </div>

                  {currentJob.status !== "done" && (
                    <div className="processing-box">
                      {currentJob.status === "failed"
                        ? currentJob.error?.message ?? "Job failed"
                        : "Processing..."}
                    </div>
                  )}

                  {resultUrl && (
                    <>
                      <img className="result-image" src={resultUrl} alt="Result" />

                      <div className="result-actions">
                        <a
                          className="primary-link"
                          href={resultUrl}
                          download={`result_${currentJob.id}.png`}
                        >
                          Download PNG
                        </a>
                      </div>
                    </>
                  )}

                  <div className="metrics">
                    {Object.entries(currentJob.timings ?? {})
                      .filter(([, value]) => value !== null && value !== undefined)
                      .map(([key, value]) => (
                        <div key={key}>
                          <span>{key}</span>
                          <b>{formatNumber(value)}</b>
                        </div>
                      ))}

                    {Object.entries(currentJob.quality ?? {})
                      .filter(([, value]) => value !== null && value !== undefined)
                      .map(([key, value]) => (
                        <div key={key}>
                          <span>{key}</span>
                          <b>{formatNumber(value)}</b>
                        </div>
                      ))}
                  </div>
                </>
              )}
            </div>
          </section>
        </section>
      </section>

      <section className="card history-card">
        <div className="history-header">
          <div>
            <div className="section-title">Job history</div>
            <h2>Latest jobs from PostgreSQL</h2>
          </div>

          <button className="ghost-button" onClick={() => void refreshJobs()}>
            Refresh
          </button>
        </div>

        <div className="table-wrap">
          <table>
            <thead>
              <tr>
                <th>Status</th>
                <th>Operation</th>
                <th>Job ID</th>
                <th>Created</th>
                <th>Speedup</th>
                <th>Result</th>
              </tr>
            </thead>

            <tbody>
              {jobs.map((job) => (
                <tr key={job.id}>
                  <td>
                    <span className={statusClass(job.status)}>{job.status}</span>
                  </td>
                  <td>{job.operation}</td>
                  <td className="mono">{job.id}</td>
                  <td>{formatDate(job.created_at)}</td>
                  <td>{job.timings?.speedup ?? job.timings?.poisson_speedup ?? "—"}</td>
                  <td>
                    {job.status === "done" ? (
                      <a
                        href={`${API_BASE}/api/jobs/${job.id}/result`}
                        target="_blank"
                        rel="noreferrer"
                      >
                        open
                      </a>
                    ) : (
                      "—"
                    )}
                  </td>
                </tr>
              ))}

              {jobs.length === 0 && (
                <tr>
                  <td colSpan={6}>Jobs пока нет.</td>
                </tr>
              )}
            </tbody>
          </table>
        </div>
      </section>
    </main>
  );
}