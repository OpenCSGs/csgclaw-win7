import { execFile } from "node:child_process";
import { existsSync } from "node:fs";
import path from "node:path";
import { promisify } from "node:util";
import { app } from "electron";
import type {
  DesktopUpdateChannel,
  DesktopUpdateStatus,
} from "../shared/desktopBridge.types";
import { inferDesktopUpdateChannel } from "../shared/releaseVersion";

// This branch builds the Win7 distribution. Never request ordinary release/beta
// feeds or launch an installer that would replace it with a modern runtime.
export class DesktopUpdater {
  private readonly status: DesktopUpdateStatus;

  constructor(
    private readonly publishStatus: (status: DesktopUpdateStatus) => void,
    _beforeInstall: () => Promise<void>,
    version = app.getVersion(),
  ) {
    this.status = {
      state: "unsupported",
      channel: inferDesktopUpdateChannel(version),
      currentVersion: version,
      message:
        "Automatic updates are disabled in the Windows 7 compatibility build.",
    };
  }

  private startupCleanup?: Promise<void>;

  async previousVersion(action: "ready" | "previous" | "clear") {
    const root = path.dirname(process.execPath);
    const helper = path.join(process.resourcesPath, "win7-upgrade.exe");
    if (
      !app.isPackaged ||
      !existsSync(helper) ||
      !existsSync(path.join(root, "win7-install.ini"))
    )
      return null;
    const run = (command: string) =>
      promisify(execFile)(helper, [command, root], { windowsHide: true });
    if (action === "ready") {
      this.startupCleanup = run("ready").then(() => undefined);
      try {
        await this.startupCleanup;
      } finally {
        this.startupCleanup = undefined;
      }
      return null;
    }
    await this.startupCleanup;
    if (action === "clear") await run("clear");
    const { stdout } = await run("previous");
    return JSON.parse(stdout) as { build: string; bytes: number } | null;
  }

  currentStatus(): DesktopUpdateStatus {
    return { ...this.status };
  }

  startBackgroundChecks(): void {
    this.publishStatus(this.currentStatus());
  }

  stopBackgroundChecks(): void {
    // No timers, network requests, or update processes are created.
  }

  async setChannel(_channel: DesktopUpdateChannel): Promise<void> {
    this.publishStatus(this.currentStatus());
  }

  async checkForUpdates(): Promise<void> {
    this.publishStatus(this.currentStatus());
  }

  async installDownloadedUpdate(): Promise<void> {
    throw new Error(this.status.message);
  }
}
