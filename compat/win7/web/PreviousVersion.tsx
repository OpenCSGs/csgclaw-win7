import { useEffect, useState } from "react";
import { Button } from "@/components/ui";
import type { TranslateFn } from "@/models/conversations";
import { formatFileSize } from "@/shared/lib/fileSize";
import { confirmWithFocusRecovery } from "@/shared/platform/confirm";
import { getDesktopBridge } from "@/shared/platform/desktopBridge";

export function PreviousVersion({ t }: { t: TranslateFn }) {
  const [previous, setPrevious] = useState<{ build: string; bytes: number } | null>(null);
  const [failed, setFailed] = useState(false);
  const [busy, setBusy] = useState(false);
  const manage = getDesktopBridge()?.previousVersion;

  useEffect(() => {
    let active = true;
    void manage?.("previous").then(
      (value) => {
        if (active) setPrevious(value);
      },
      () => {
        if (active) setFailed(true);
      },
    );
    return () => {
      active = false;
    };
  }, [manage]);

  async function apply() {
    if (!manage || busy || (previous && !confirmWithFocusRecovery(t("confirmClearPreviousBuild")))) return;
    setBusy(true);
    setFailed(false);
    try {
      setPrevious(await manage(previous ? "clear" : "previous"));
    } catch {
      setFailed(true);
    } finally {
      setBusy(false);
    }
  }

  if (!previous && !failed && !busy) return null;
  return (
    <div className="flex flex-wrap items-center justify-between gap-2 break-all text-sm">
      {previous ? (
        <span>{t("previousBuild", { build: previous.build, size: formatFileSize(previous.bytes, "binary") })}</span>
      ) : null}
      {failed ? <span role="alert">{t("previousBuildError")}</span> : null}
      <Button size="sm" variant="secondaryGray" loading={busy} onClick={() => void apply()}>
        {t(previous ? "clearPreviousBuild" : "retry")}
      </Button>
    </div>
  );
}
