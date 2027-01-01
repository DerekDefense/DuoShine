import { callable, definePlugin, toaster } from "@decky/api";
import { ButtonItem, ConfirmModal, DialogButton, Field, Focusable, Navigation, PanelSection, PanelSectionRow, QuickAccessTab, ToggleField, showModal, staticClasses } from "@decky/ui";
import { FC, ReactNode, useEffect, useState } from "react";

type Stream = { width: number; height: number; fps: number; kilobits: number; codec: string; encoder: string; hdr: boolean; bits: number; fullColour: boolean; screen?: string };
type Waiting = { id: string; name: string; address: string };
type Update = {
  version?: string; automatic?: boolean; prereleases?: boolean; checking?: boolean; checked?: number; streaming?: boolean; canInstall?: boolean; panel?: string; panelFile?: string;
  available?: { version: string; prerelease: boolean; notes: string; skipped: boolean } | null;
  installing?: { version: string }; trouble?: string; refused?: string; failed?: string; cameFrom?: string;
};
type State = { installed: boolean; running?: boolean; address?: string; games?: boolean; streams?: Stream[]; pyrowave?: boolean; version?: string; screen?: string; why?: string; wake?: string; wakeWhy?: string; pictures?: string };

const getState = callable<[], State>("state");
const getWaiting = callable<[], Waiting[]>("waiting");
const pair = callable<[string, string], string>("pair");
const run = callable<[boolean], void>("run");
const restart = callable<[], void>("restart");
const showGames = callable<[boolean], void>("show_games");
const letWake = callable<[boolean], void>("let_wake");

const report = callable<[], string>("report");
const ownScreen = callable<[boolean], string>("own_screen");
const screenWait = callable<[], number>("screen_wait");
const cancelScreen = callable<[], void>("cancel_screen");
/** What DuoShine knows about new versions, after doing what the word says. */
const update = callable<[string, string], Update>("update");

const codecs: Record<string, string> = { h264: "H.264", hevc: "HEVC", av1: "AV1", pyrowave: "PyroWave" };

/** Four digits, by controller or touch, without the keyboard getting in the way. */
const Keypad: FC<{ done: (pin: string) => Promise<void> }> = ({ done }) => {
  const [pin, setPin] = useState("");
  const [busy, setBusy] = useState(false);
  const add = async (digit: string) => {
    const next = (pin + digit).slice(0, 4);
    setPin(next);
    if (next.length < 4) return;
    setBusy(true);
    await done(next);
    setBusy(false);
    setPin("");
  };
  const key = (label: string, press: () => void) => (
    <DialogButton key={label} disabled={busy} onClick={press} style={{ minWidth: 0, width: "31%", padding: "8px 0", margin: "1%" }}>{label}</DialogButton>
  );
  return (
    <div style={{ padding: "0 16px" }}>
      <div style={{ fontSize: 30, fontWeight: 700, letterSpacing: 14, textAlign: "center", padding: "4px 0 10px 14px" }}>{pin.padEnd(4, "·")}</div>
      <Focusable style={{ display: "flex", flexWrap: "wrap" }} flow-children="grid">
        {["1", "2", "3", "4", "5", "6", "7", "8", "9"].map((d) => key(d, () => add(d)))}
        {key("Clear", () => setPin(""))}
        {key("0", () => add("0"))}
        {key("⌫", () => setPin(pin.slice(0, -1)))}
      </Focusable>
    </div>
  );
};

/** Who is asking, and then their PIN. A PIN belongs to one device, so with several asking the user says which one is theirs. */
const Pairing: FC<{ done: () => void }> = ({ done }) => {
  const [waiting, setWaiting] = useState<Waiting[]>([]);
  const [chosen, setChosen] = useState<string>();

  useEffect(() => {
    const look = async () => setWaiting(await getWaiting());
    look();
    const clock = setInterval(look, 2000);
    return () => clearInterval(clock);
  }, []);

  const device = waiting.length === 1 ? waiting[0] : waiting.find((d) => d.id === chosen);
  if (!waiting.length)
    return <PanelSectionRow><Field label="No device is asking" description="On the device, choose this PC and press Pair. It shows four digits, and appears here." /></PanelSectionRow>;
  if (!device)
    return (
      <>
        <PanelSectionRow><Field label="More than one is asking" description="Choose yours. Its address is in its Settings, under Wi-Fi, behind the network’s (i)." /></PanelSectionRow>
        {waiting.map((d) => <PanelSectionRow key={d.id}><ButtonItem layout="below" onClick={() => setChosen(d.id)} description={d.address}>{d.name}</ButtonItem></PanelSectionRow>)}
      </>
    );
  return (
    <>
      <PanelSectionRow><Field label={device.name} description={`${device.address} is asking. If that is your device, enter its PIN.`} /></PanelSectionRow>
      <PanelSectionRow>
        <Keypad key={device.id} done={async (pin) => { toaster.toast({ title: "DuoShine", body: await pair(pin, device.id) }); done(); }} />
      </PanelSectionRow>
    </>
  );
};

/** Notes from a release page, as plain text. */
const plain = (notes: string) => notes.replace(/^[-*] /gm, "• ").replace(/^#+ |[*`]/gm, "").replace(/\[([^\]]*)\]\([^)]*\)/g, "$1");

/** Decky's own store installs a plugin with this. It isn't promised to plugins, so one day it may be gone. */
const decky = () => (window as unknown as { DeckyBackend?: { call?: (route: string, ...args: unknown[]) => Promise<unknown> } }).DeckyBackend;
const byHand = "In Decky’s settings, under Developer: Install Plugin from ZIP File, then .local/share/duoshine/share/DuoShine-decky.zip";

/** The panel that Decky was asked for last, so that it is asked only once without a press on the button. */
let offered = "";

/** Decky asks whether the panel that came with DuoShine shall take the place of this one, and does it after a yes. */
const updatePanel = async (now: Update) => {
  offered = now.panel ?? "";
  try {
    await decky()!.call!("utilities/install_plugin", `file://${now.panelFile}`, "DuoShine", now.panel, "", 2); // 2: an update
  } catch {
    toaster.toast({ title: "Decky didn’t update this panel", body: byHand, duration: 12000 });
  }
};

/** Whether there is a newer DuoShine. */
const useUpdates = () => {
  const [state, setState] = useState<Update>({});
  const [installing, setInstalling] = useState<string>();

  useEffect(() => {
    const look = async () => {
      const now = await update("state", "");
      if (now.version) setState(now);
      if (now.failed || (now.version && now.version === installing)) setInstalling(undefined);
      // They have just updated DuoShine here, and the panel belongs to it.
      if (now.version && now.version === installing && now.panel && now.panel !== offered && decky()?.call) updatePanel(now);
    };
    look();
    const clock = setInterval(look, installing || state.checking ? 1500 : 5000);
    return () => clearInterval(clock);
  }, [installing, state.checking]);

  const ask = async (word: string, what = "") => {
    if (word === "automatic" || word === "prereleases") setState({ ...state, [word]: what === "on" });
    const now = await update(word, what);
    if (now.version) setState(now);
    if (now.refused) toaster.toast({ title: "DuoShine", body: now.refused });
    if (word === "install" && !now.version) toaster.toast({ title: "DuoShine", body: "It didn’t answer, so nothing was changed. Try again." });
    if (word === "install" && now.version && !now.refused) setInstalling(what);
  };
  return { state, installing: installing ?? state.installing?.version, ask };
};
type Updates = ReturnType<typeof useUpdates>;

/**
 * At the top of the panel: one button that looks for a new version, and becomes the one that installs it. It stays the same button all
 * the way, never greyed out while it works, so that a controller stays on it. Nothing is installed without a yes.
 */
const Version: FC<Updates> = ({ state, installing, ask }) => {
  const offer = state.available;
  const isOffered = !!offer && !offer.skipped && !installing;
  const canInstall = isOffered && !!state.canInstall;
  if (!state.version && !installing) return null;
  const askToInstall = () => offer && showModal(
    <ConfirmModal
      strTitle={`Update to DuoShine ${offer.version}?`}
      strDescription={<div style={{ whiteSpace: "pre-line" }}>{`${offer.notes ? plain(offer.notes) + "\n\n" : ""}DuoShine restarts. Your settings and paired devices stay.`}</div>}
      strOKButtonText="Update"
      onOK={() => ask("install", offer.version)} />,
  );
  const press = () => {
    if (installing || state.checking) return;
    if (canInstall) askToInstall(); else ask("check");
  };
  const label = installing ? `Installing ${installing}…` : state.checking ? "Checking…" : canInstall ? `Update to ${offer?.version}…` : "Check for updates";
  const words = installing ? "DuoShine restarts by itself. This takes about a minute."
    : state.checking ? "Looking for a newer version."
    : isOffered ? `${canInstall ? "" : `${offer?.version} is available, but can’t be installed from here. `}You have ${state.version}.${offer?.prerelease ? " The new one is a prerelease." : ""}${state.streaming ? " You can update when nothing is streaming." : ""}`
    : state.trouble ?? (offer?.skipped ? `You skipped ${offer.version}.` : state.checked ? "This is the newest version." : undefined);
  return (
    <PanelSection title={state.version ? `Version ${state.version}` : "Update"}>
      {state.failed && !installing && <PanelSectionRow><Field label="The update didn’t work" description={state.failed} /></PanelSectionRow>}
      <PanelSectionRow><ButtonItem layout="below" disabled={canInstall && !!state.streaming && !state.checking} onClick={press} description={words}>{label}</ButtonItem></PanelSectionRow>
      {canInstall && <PanelSectionRow><ButtonItem layout="below" onClick={() => offer && ask("skip", offer.version)}>Skip this version</ButtonItem></PanelSectionRow>}
      {state.panel && !isOffered && !installing && (
        <>
          <PanelSectionRow><Field label={`This panel can be updated to ${state.panel}`} description={decky()?.call ? "It came with DuoShine. Decky asks before it changes anything." : byHand} /></PanelSectionRow>
          {decky()?.call && <PanelSectionRow><ButtonItem layout="below" onClick={() => updatePanel(state)}>Update this panel…</ButtonItem></PanelSectionRow>}
        </>
      )}
    </PanelSection>
  );
};

/** At the end of the panel, as they are seldom changed. */
const UpdateSettings: FC<Updates> = ({ state, installing, ask }) => {
  if (installing || !state.version) return null;
  return (
    <PanelSection title="Updates">
      <PanelSectionRow>
        <ToggleField label="Look once a day" description="And tell you. Nothing is installed by itself" checked={!!state.automatic} onChange={(on) => ask("automatic", on ? "on" : "off")} />
      </PanelSectionRow>
      <PanelSectionRow>
        <ToggleField label="Include prereleases" description="Early versions, for trying out" checked={!!state.prereleases} onChange={(on) => ask("prereleases", on ? "on" : "off")} />
      </PanelSectionRow>
    </PanelSection>
  );
};

/** Tells about a new version once, wherever one is in Gaming Mode, but not while a device is streaming. A press opens the panel. */
const watchForUpdates = () => {
  const told = "duoshine-update-told";
  const open = () => Navigation.OpenQuickAccessMenu(QuickAccessTab.Decky);
  const look = async () => {
    const now = await update("state", "").catch((): Update => ({}));
    if (now.cameFrom) {
      const panel = !!now.panel && now.panel !== offered;
      toaster.toast({ title: `DuoShine is now ${now.version}`, body: panel ? "Its panel has a new version too. Press to update it." : `It was ${now.cameFrom} before.`, onClick: () => { open(); if (panel && decky()?.call) updatePanel(now); } });
      await update("seen", "");
    }
    if (!now.available || now.available.skipped || !now.automatic || now.streaming || now.installing || localStorage.getItem(told) === now.available.version) return;
    localStorage.setItem(told, now.available.version);
    toaster.toast({ title: `DuoShine ${now.available.version} is available`, body: "Press here to update in Decky’s DuoShine panel.", duration: 12000, onClick: open });
  };
  const first = setTimeout(look, 30000);
  const clock = setInterval(look, 120000);
  return () => { clearTimeout(first); clearInterval(clock); };
};

const Panel: FC = () => {
  const [state, setState] = useState<State>();
  const [pairing, setPairing] = useState(false);
  const updates = useUpdates();
  const refresh = async () => setState(await getState());

  useEffect(() => {
    refresh();
    const clock = setInterval(refresh, 3000);
    return () => clearInterval(clock);
  }, []);

  if (!state) return <PanelSection title="DuoShine" />;
  if (!state.installed)
    return (
      <PanelSection title="DuoShine">
        <PanelSectionRow><Field label="DuoShine isn’t installed" description="Install it from Desktop Mode, as its README says. This panel only controls it." /></PanelSectionRow>
      </PanelSection>
    );

  return (
    <>
      {(state.running || updates.installing) && <Version {...updates} />}
      <PanelSection title={state.streams?.length ? "Playing now" : state.running ? "Ready" : "Off"}>
        {state.streams?.map((s, i) => (
          <PanelSectionRow key={i}>
            <Field label={`${s.width} × ${s.height} at ${s.fps} fps`}
              description={`${codecs[s.codec] ?? s.codec}, ${s.hdr ? "HDR" : "SDR"}, ${s.bits}-bit ${s.fullColour ? "4:4:4" : "4:2:0"}, up to ${Math.round(s.kilobits / 1000)} Mbps${s.screen === "own" ? ", on its own screen. The TV returns when you leave" : ""}`} />
          </PanelSectionRow>
        ))}
        {!state.streams?.length && state.running && (
          <PanelSectionRow><Field label={state.address} description="This PC’s address, if your device doesn’t find it by itself" /></PanelSectionRow>
        )}
        <PanelSectionRow>
          <ToggleField label="DuoShine" description="Runs beside Gaming Mode, now and at every start" checked={!!state.running}
            onChange={async (on) => { setState({ ...state, running: on }); await run(on); refresh(); }} />
        </PanelSectionRow>
      </PanelSection>
      {state.running && (
        <PanelSection title="Pair a device">
          {pairing ? (
            <Pairing done={() => setPairing(false)} />
          ) : (
            <PanelSectionRow><ButtonItem layout="below" onClick={() => setPairing(true)} description="On the device, choose this PC and press Pair. It shows four digits.">Enter the PIN</ButtonItem></PanelSectionRow>
          )}
        </PanelSection>
      )}
      {state.running && (
        <PanelSection title="Quick settings">
          <PanelSectionRow>
            <ToggleField label="Steam games one by one" description="Off shows only Gaming Mode on the device" checked={!!state.games}
              onChange={async (on) => { setState({ ...state, games: on }); await showGames(on); refresh(); }} />
          </PanelSectionRow>
          <PanelSectionRow>
            <ToggleField label="Let DuoLight change the screen" checked={!!state.screen && state.screen !== "off"}
              description={state.screen === "restart" ? "Counts from the next start of Gaming Mode" : state.screen?.startsWith("waiting") ? "Gaming Mode restarts in a moment" : state.why || "While you play, Gaming Mode has your device’s own size, speed and HDR. When you leave, the TV has it again"}
              onChange={(on) => askForScreen(on)} />
          </PanelSectionRow>
          {state.wake && !["none", "other"].includes(state.wake) && (
            <PanelSectionRow>
              <ToggleField label="Wake from DuoLight" description={["on", "off"].includes(state.wake) ? "Your device can wake this PC from sleep, if its BIOS allows Wake on LAN" : state.wakeWhy} checked={state.wake !== "off"}
                onChange={async (on) => { setState({ ...state, wake: on ? "on" : "off" }); await letWake(on); refresh(); }} />
            </PanelSectionRow>
          )}
          <PanelSectionRow><ButtonItem layout="below" onClick={async () => { await restart(); refresh(); }}>Restart DuoShine</ButtonItem></PanelSectionRow>
          <PanelSectionRow><SaveReport /></PanelSectionRow>
        </PanelSection>
      )}
      {state.pictures && (
        <PanelSection title="Test pictures">
          <PanelSectionRow><OpenPictures command={state.pictures} /></PanelSectionRow>
          <PanelSectionRow>
            <ButtonItem layout="below" description="Blur Busters’ motion tests, on the internet. In Steam’s browser, so without HDR, and only as smooth as that browser is"
              onClick={() => { Navigation.NavigateToExternalWeb("https://testufo.com/"); Navigation.CloseSideMenus(); }}>Open testufo.com</ButtonItem>
          </PanelSectionRow>
        </PanelSection>
      )}
      {state.running && <UpdateSettings {...updates} />}
    </>
  );
};

/** For when something goes wrong: a file on the desktop, so that nobody has to type a command. */
const SaveReport: FC = () => {
  const [busy, setBusy] = useState(false);
  const save = async () => { setBusy(true); toaster.toast({ title: "DuoShine", body: await report() }); setBusy(false); };
  return <ButtonItem layout="below" disabled={busy} description="What this PC can do and what went wrong, without names and addresses" onClick={save}>Save a report</ButtonItem>;
};

/** What is used of Steam's own list of games. */
type App = { appid: number; display_name: string; GetGameID: () => string };
type Steam = {
  SteamClient: { Apps: {
    AddShortcut: (name: string, program: string, folder: string, options: string) => Promise<number>;
    SetShortcutName: (id: number, name: string) => void; SetShortcutExe: (id: number, program: string) => void; SetShortcutLaunchOptions: (id: number, options: string) => void;
    RunGame: (game: string, options: string, _: number, from: number) => void;
  } };
  appStore: { allApps?: App[]; GetAppOverviewByAppID: (id: number) => App | null };
};
const pictureName = "DuoShine Test Pictures";

/**
 * Steam only puts what it started itself in front in Gaming Mode, with a controller. So the test pictures are an entry in the library,
 * as any program of the user's own can be. It is made the first time and used again after that.
 */
const openPictures = async (command: string) => {
  const { SteamClient: { Apps }, appStore } = window as unknown as Steam;
  let app = appStore.allApps?.find((one) => one.display_name === pictureName) ?? null;
  const id = app?.appid ?? await Apps.AddShortcut(pictureName, command, "", "");
  // The new entry takes a moment to appear in Steam's list, under the name of its file.
  for (let i = 0; !app && i < 50; i++) { await new Promise((done) => setTimeout(done, 100)); app = appStore.GetAppOverviewByAppID(id); }
  if (!app) throw new Error("no entry");
  Apps.SetShortcutName(id, pictureName);
  Apps.SetShortcutExe(id, `"${command}"`);
  Apps.SetShortcutLaunchOptions(id, "pictures");
  await new Promise((done) => setTimeout(done, 500));
  Navigation.CloseSideMenus();
  Apps.RunGame(app.GetGameID(), "", -1, 100);
};

const OpenPictures: FC<{ command: string }> = ({ command }) => {
  const [busy, setBusy] = useState(false);
  const open = async () => {
    setBusy(true);
    try { await openPictures(command); }
    catch { toaster.toast({ title: "Steam didn’t open them", body: `In Desktop Mode, add ${command} to Steam as a non-Steam game, with “pictures” as its launch option.`, duration: 12000 }); }
    setBusy(false);
  };
  return <ButtonItem layout="below" disabled={busy} description="Light, sharpness, motion and delay, to compare your device with the TV. Steam keeps them in your library, under Non-Steam" onClick={open}>Open test pictures</ButtonItem>;
};

/** What to say when it didn't work. */
const changeScreen = async (on: boolean) => {
  const answer = await ownScreen(on);
  if (answer) toaster.toast({ title: "DuoShine", body: answer });
};

/**
 * Turning it on restarts Gaming Mode once, so it is explained and asked first. The dialog stays until that happens. When Steam has
 * only just started, that can take a minute, so it counts down, and Cancel leaves everything as it was.
 */
const ScreenQuestion: FC<{ closeModal?: () => void }> = ({ closeModal }) => {
  const [busy, setBusy] = useState(false);
  const [left, setLeft] = useState(0);
  useEffect(() => {
    if (!busy) return;
    const look = async () => setLeft(await screenWait());
    const first = setTimeout(look, 300), clock = setInterval(look, 1000);
    return () => { clearTimeout(first); clearInterval(clock); };
  }, [busy]);
  return (
    <ConfirmModal
      closeModal={closeModal}
      strTitle={!busy ? "Let DuoLight change the screen?" : left > 0 ? `Gaming Mode restarts in ${left} second${left === 1 ? "" : "s"}` : "Gaming Mode restarts now"}
      strDescription={!busy ? <>
        <div>While you play, the TV is dark and Gaming Mode has a screen made for your device. When you leave, the TV has it again, and your game goes on.</div>
        <div style={{ marginTop: "0.8em" }}>DuoShine’s own version of the program that draws Gaming Mode takes over for this, on the TV too. If it ever fails, SteamOS’s own returns by itself.</div>
        <div style={{ marginTop: "0.8em" }}>Gaming Mode restarts once now. A running game is closed.</div>
      </> : left > 0 ? "Steam has only just started, and SteamOS takes a restart in its first minute for a fault. There is nothing you need to do. Until then you can cancel, and nothing is changed." : "This takes a few seconds."}
      strOKButtonText={busy ? "Restarting…" : "Restart Gaming Mode"}
      bOKDisabled={busy}
      onOK={async () => { setBusy(true); await changeScreen(true); }}
      onCancel={async () => { if (busy) await cancelScreen(); }} />
  );
};
const askForScreen = (on: boolean) => { if (on) showModal(<ScreenQuestion />); else changeScreen(false); };

/** Two screens meeting at a fold. */
const Icon: FC = () => (
  <svg viewBox="0 0 24 24" width="1em" height="1em" fill="currentColor"><path d="M3 7.5 11 5v14l-8-2.500zM13 5l8 2.500v9L13 19z" /></svg>
);

/**
 * Decky goes on showing the panel that was open when it loads a newer one, until one leaves it and comes back. So the new one takes its
 * place. Decky doesn't promise plugins this either: without it, everything is as it was.
 */
const takeOver = (content: ReactNode) => {
  type Plugin = { name: string; content?: ReactNode };
  type Loader = { deckyState?: { publicState: () => { plugins: Plugin[]; activePlugin: Plugin | null }; setActivePlugin: (name: string) => void } };
  let left = 100;
  const clock = setInterval(() => {
    try {
      const loader = (window as unknown as { DeckyPluginLoader?: Loader }).DeckyPluginLoader?.deckyState;
      const now = loader?.publicState();
      const me = now?.plugins.find((one) => one.content === content); // only there once Decky has finished loading it
      if (!me && --left > 0) return;
      if (me && now?.activePlugin?.name === me.name && now.activePlugin !== me) loader?.setActivePlugin(me.name);
    } catch { /* another Decky, which does this differently */ }
    clearInterval(clock);
  }, 100);
  return () => clearInterval(clock);
};

export default definePlugin(() => {
  const content = <Panel />;
  const stops = [watchForUpdates(), takeOver(content)];
  return { name: "DuoShine", titleView: <div className={staticClasses.Title}>DuoShine</div>, content, icon: <Icon />, onDismount: () => stops.forEach((stop) => stop()) };
});
