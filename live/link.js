/* SOS Mesh - live link between the jury's phone page and the network simulator.
   Messages travel through a free public MQTT relay (broker) over secure WebSocket.
   Topics:  <room>/sos     phone -> simulator   {mid, box, type, people, needs, note, ts}
            <room>/status  simulator -> phone   {mid, stage, hops, delay}
   The room name is random so nobody else hears our messages. Public relays carry no
   guarantee of service: keep the "phone on the PC" mode as a backup. */
window.SOS_CONFIG = window.SOS_CONFIG || {
  room: "habitat-g4-vqnqpcs0aa",
  brokers: ["wss://broker.hivemq.com:8884/mqtt", "wss://broker.emqx.io:8084/mqtt"]
};

window.SosLink = (function () {
  const cfg = window.SOS_CONFIG;
  const topic = name => cfg.room + "/" + name;
  const cid = () => "sos-" + Math.random().toString(16).slice(2, 10);

  // Simulator side: connects to EVERY relay at once, so a phone on any relay is heard.
  function listen(onSos, onState) {
    const clients = [];
    const seen = new Set();
    let up = 0;
    const report = () => onState && onState(up, cfg.brokers.length);
    cfg.brokers.forEach(url => {
      let c;
      try { c = mqtt.connect(url, { clientId: cid(), reconnectPeriod: 3000, connectTimeout: 8000, clean: true }); }
      catch (e) { return; }
      let isUp = false;
      c.on("connect", () => { if (!isUp) { isUp = true; up++; report(); } c.subscribe(topic("sos"), { qos: 1 }); });
      c.on("close", () => { if (isUp) { isUp = false; up--; report(); } });
      c.on("error", () => {});
      c.on("message", (t, buf) => {
        let m; try { m = JSON.parse(buf.toString()); } catch (e) { return; }
        if (!m || typeof m.mid !== "string" || seen.has(m.mid)) return;   // same message via 2 relays: once
        seen.add(m.mid);
        onSos(m);
      });
      clients.push(c);
    });
    return {
      status(obj) { const s = JSON.stringify(obj); clients.forEach(c => { if (c.connected) c.publish(topic("status"), s, { qos: 1 }); }); }
    };
  }

  // Phone side: uses the first relay that answers.
  function connectPhone(onStatus) {
    return new Promise((resolve, reject) => {
      let i = 0;
      const tryNext = () => {
        if (i >= cfg.brokers.length) { reject(new Error("no relay")); return; }
        const url = cfg.brokers[i++];
        let done = false, c;
        try { c = mqtt.connect(url, { clientId: cid(), reconnectPeriod: 0, connectTimeout: 6000, clean: true }); }
        catch (e) { tryNext(); return; }
        const timer = setTimeout(() => { if (!done) { done = true; try { c.end(true); } catch (e) {} tryNext(); } }, 7000);
        c.on("connect", () => {
          if (done) return; done = true; clearTimeout(timer);
          c.subscribe(topic("status"), { qos: 1 });
          c.on("message", (t, buf) => { try { onStatus(JSON.parse(buf.toString())); } catch (e) {} });
          resolve({
            send(obj) { return new Promise((ok, ko) => c.publish(topic("sos"), JSON.stringify(obj), { qos: 1 }, err => err ? ko(err) : ok())); }
          });
        });
        c.on("error", () => { if (!done) { done = true; clearTimeout(timer); try { c.end(true); } catch (e) {} tryNext(); } });
      };
      tryNext();
    });
  }

  return { listen, connectPhone };
})();
