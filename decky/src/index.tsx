import { callable, definePlugin, toaster } from "@decky/api";
import { ButtonItem, ConfirmModal, DialogButton, Field, Focusable, PanelSection, PanelSectionRow, ToggleField, showModal, staticClasses } from "@decky/ui";
import { FC, useEffect, useState } from "react";

type Stream = { width: number; height: number; fps: number; kilobits: number; codec: string; encoder: string; hdr: boolean; bits: number; fullColour: boolean };
type Waiting = { id: string; name: string; address: string };
type State = { installed: boolean; running?: boolean; address?: string; games?: boolean; streams?: Stream[]; pyrowave?: boolean; version?: string; screen?: string };

const getState = callable<[], State>("state");
const getWaiting = callable<[], Waiting[]>("waiting");
const pair = callable<[string, string], string>("pair");
const run = callable<[boolean], void>("run");
const restart = callable<[], void>("restart");
const showGames = callable<[boolean], void>("show_games");

const ownScreen = callable<[boolean], string>("own_screen");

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

/** Who is asking, and then their PIN. A PIN belongs to one device, so with several asking the owner says which one is theirs. */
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

const Panel: FC = () => {
  const [state, setState] = useState<State>();
  const [pairing, setPairing] = useState(false);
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
      <PanelSection title={state.streams?.length ? "Playing now" : state.running ? "Ready" : "Off"}>
        {state.streams?.map((s, i) => (
          <PanelSectionRow key={i}>
            <Field label={`${s.width} × ${s.height} at ${s.fps} fps`}
              description={`${codecs[s.codec] ?? s.codec}, ${s.hdr ? "HDR" : "SDR"}, ${s.bits}-bit ${s.fullColour ? "4:4:4" : "4:2:0"}, up to ${Math.round(s.kilobits / 1000)} Mbps`} />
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
            <ToggleField label="A screen for your device" description="Gaming Mode at the device’s own size and speed, with HDR. The TV stays dark" checked={!!state.screen && state.screen !== "off"}
              onChange={(on) => askForScreen(on)} />
          </PanelSectionRow>
          <PanelSectionRow><ButtonItem layout="below" onClick={async () => { await restart(); refresh(); }}>Restart DuoShine</ButtonItem></PanelSectionRow>
        </PanelSection>
      )}
    </>
  );
};

/** Changing the screen restarts Gaming Mode, so it is explained and asked first. */
const askForScreen = (on: boolean) => showModal(
  <ConfirmModal
    strTitle={on ? "Move Gaming Mode to your device?" : "Bring Gaming Mode back to the TV?"}
    strDescription={on
      ? "Gaming Mode restarts on a screen made for your device: its exact size and speed, with HDR. The TV stays dark and a running game is closed. If Steam has only just started, it waits until its first minute is over. Then open DuoLight again. This switch brings the TV back, and so does restarting the PC."
      : "Gaming Mode restarts on the TV. A running game is closed."}
    strOKButtonText={on ? "Move it" : "Use the TV"}
    onOK={async () => {
      const answer = await ownScreen(on);
      if (answer) toaster.toast({ title: "DuoShine", body: answer });
    }} />,
);

/** Two screens meeting at a fold. */
const Icon: FC = () => (
  <svg viewBox="0 0 24 24" width="1em" height="1em" fill="currentColor"><path d="M3 7.5 11 5v14l-8-2.500zM13 5l8 2.500v9L13 19z" /></svg>
);

export default definePlugin(() => ({ name: "DuoShine", titleView: <div className={staticClasses.Title}>DuoShine</div>, content: <Panel />, icon: <Icon /> }));
