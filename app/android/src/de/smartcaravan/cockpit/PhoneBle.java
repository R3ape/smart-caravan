package de.smartcaravan.cockpit;

import android.annotation.SuppressLint;
import android.bluetooth.BluetoothAdapter;
import android.bluetooth.BluetoothDevice;
import android.bluetooth.BluetoothGatt;
import android.bluetooth.BluetoothGattCallback;
import android.bluetooth.BluetoothGattCharacteristic;
import android.bluetooth.BluetoothGattDescriptor;
import android.bluetooth.BluetoothGattService;
import android.bluetooth.BluetoothManager;
import android.bluetooth.BluetoothProfile;
import android.bluetooth.le.BluetoothLeScanner;
import android.bluetooth.le.ScanCallback;
import android.bluetooth.le.ScanFilter;
import android.bluetooth.le.ScanResult;
import android.bluetooth.le.ScanSettings;
import android.content.Context;
import android.os.ParcelUuid;

import org.json.JSONObject;

import java.io.IOException;
import java.util.Collections;
import java.util.UUID;
import java.util.concurrent.LinkedBlockingQueue;
import java.util.concurrent.TimeUnit;

/**
 * Eine Verbindung zum Display ueber Bluetooth. {@link #connect} und {@link #call} blockieren und
 * duerfen nicht im Haupt-Thread laufen. Die Berechtigungen prueft die Activity vorher.
 */
@SuppressLint("MissingPermission")
@SuppressWarnings("deprecation")
final class PhoneBle {
    private static final UUID SERVICE = UUID.fromString("5ca7ab20-0001-4b00-8b00-000000000001");
    private static final UUID REQUEST = UUID.fromString("5ca7ab20-0002-4b00-8b00-000000000001");
    private static final UUID RESPONSE = UUID.fromString("5ca7ab20-0003-4b00-8b00-000000000001");
    private static final UUID WARNINGS = UUID.fromString("5ca7ab20-0005-4b00-8b00-000000000001");
    private static final UUID CCCD = UUID.fromString("00002902-0000-1000-8000-00805f9b34fb");

    private final Context context;
    private final Runnable lost;
    /** Ergebnisse der GATT-Schritte; es laeuft immer nur einer. Negativ heisst getrennt. */
    private final LinkedBlockingQueue<Integer> results = new LinkedBlockingQueue<>();
    private final PhoneProto.Session session = new PhoneProto.Session(this::write, 15000);
    private BluetoothGatt gatt;
    private BluetoothGattCharacteristic request;
    private volatile boolean ready;
    private volatile boolean closed;
    /** Laeuft bei jeder Warnmeldung des Displays, im Bluetooth-Thread. */
    private volatile Runnable warned;
    private volatile boolean listening;

    PhoneBle(Context context, Runnable lost) {
        this.context = context.getApplicationContext();
        this.lost = lost;
    }

    static BluetoothAdapter adapter(Context context) {
        BluetoothManager manager = context.getSystemService(BluetoothManager.class);
        return manager == null ? null : manager.getAdapter();
    }

    /** Sucht das Display (mit Adresse: nur dieses), verbindet, verschluesselt und abonniert. */
    String connect(String address) throws IOException {
        BluetoothAdapter adapter = adapter(context);
        if (adapter == null || !adapter.isEnabled()) throw new IOException(L.t("Bluetooth ist ausgeschaltet."));
        BluetoothDevice device = find(adapter, address);
        if (closed) throw new IOException(L.t("Abgebrochen"));
        results.clear();
        gatt = device.connectGatt(context, false, callback, BluetoothDevice.TRANSPORT_LE);
        if (gatt == null) throw new IOException(L.t("Verbindung ließ sich nicht aufbauen."));
        if (closed) {   // waehrend des Aufbaus aufgegeben
            gatt.close();
            throw new IOException(L.t("Abgebrochen"));
        }
        await(12000);
        if (gatt.requestMtu(247)) await(5000);
        if (!gatt.discoverServices()) throw new IOException(L.t("Dienste nicht lesbar."));
        await(8000);
        BluetoothGattService service = gatt.getService(SERVICE);
        if (service == null) throw new IOException(L.t("Dieses Display kennt den Handy-Zugang noch nicht (ab Cockpit 2.2.0)."));
        request = service.getCharacteristic(REQUEST);
        BluetoothGattCharacteristic response = service.getCharacteristic(RESPONSE);
        if (request == null || response == null) throw new IOException(L.t("Handy-Zugang unvollständig."));
        bond(device);
        BluetoothGattDescriptor descriptor = response.getDescriptor(CCCD);
        if (descriptor == null || !gatt.setCharacteristicNotification(response, true)) {
            throw new IOException(L.t("Antworten ließen sich nicht abonnieren."));
        }
        descriptor.setValue(BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE);
        if (!gatt.writeDescriptor(descriptor)) throw new IOException(L.t("Antworten ließen sich nicht abonnieren."));
        await(8000);
        ready = true;
        return device.getAddress();
    }

    /**
     * Nach der Anmeldung: Warnmeldung abonnieren und einmal lesen (ab Cockpit 2.3.3).
     * false: aeltere Firmware, dann muss selbst gefragt werden.
     */
    boolean listen(Runnable changed) {
        BluetoothGattService service = ready ? gatt.getService(SERVICE) : null;
        BluetoothGattCharacteristic warnings = service == null ? null : service.getCharacteristic(WARNINGS);
        BluetoothGattDescriptor descriptor = warnings == null ? null : warnings.getDescriptor(CCCD);
        if (descriptor == null || !gatt.setCharacteristicNotification(warnings, true)) return false;
        warned = changed;
        try {
            results.clear();
            descriptor.setValue(BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE);
            if (!gatt.writeDescriptor(descriptor)) return false;
            await(8000);
            listening = true;
            // Der Wert selbst wird nicht gebraucht: danach wird ohnehin die ganze Liste geholt.
            if (gatt.readCharacteristic(warnings)) await(5000);
        } catch (IOException e) {
            // Ohne Abonnement wird weiter gefragt.
        }
        return listening;
    }

    boolean listening() {
        return listening && ready;
    }

    private BluetoothDevice find(BluetoothAdapter adapter, String address) throws IOException {
        BluetoothLeScanner scanner = adapter.getBluetoothLeScanner();
        if (scanner == null) throw new IOException(L.t("Bluetooth ist ausgeschaltet."));
        LinkedBlockingQueue<BluetoothDevice> found = new LinkedBlockingQueue<>();
        ScanCallback scan = new ScanCallback() {
            @Override
            public void onScanResult(int type, ScanResult result) {
                if (address == null || address.equals(result.getDevice().getAddress())) found.add(result.getDevice());
            }
        };
        scanner.startScan(Collections.singletonList(
                        new ScanFilter.Builder().setServiceUuid(new ParcelUuid(SERVICE)).build()),
                new ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build(), scan);
        try {
            BluetoothDevice device = found.poll(address == null ? 10 : 7, TimeUnit.SECONDS);
            if (device == null) throw new IOException(L.t("Kein Display in Reichweite gefunden."));
            return device;
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
            throw new IOException(L.t("Abgebrochen"));
        } finally {
            if (adapter.isEnabled()) scanner.stopScan(scan);
        }
    }

    /** Koppeln des Betriebssystems (ohne Code), damit die Verbindung verschluesselt ist. */
    private void bond(BluetoothDevice device) throws IOException {
        if (device.getBondState() == BluetoothDevice.BOND_BONDED) return;
        if (device.getBondState() == BluetoothDevice.BOND_NONE && !device.createBond()) {
            throw new IOException(L.t("Verschlüsselung ließ sich nicht starten."));
        }
        // Android zeigt dazu einen Dialog, deshalb grosszuegig warten.
        for (int i = 0; i < 150; i++) {
            sleep(200);
            if (closed) break;
            if (device.getBondState() == BluetoothDevice.BOND_BONDED) return;
            if (i > 10 && device.getBondState() == BluetoothDevice.BOND_NONE) break;
        }
        throw new IOException(L.t("Die Bluetooth-Kopplung wurde nicht bestätigt."));
    }

    /** Anfrage wie an die Weboberflaeche, plus die Befehle unter /ble/. */
    PhoneProto.Reply call(String method, String path, String body) throws IOException {
        if (!ready) throw new IOException(L.t("Bluetooth-Verbindung getrennt"));
        try {
            return session.call(method, path, body);
        } catch (IOException e) {
            // Nach einer ausgebliebenen Antwort neu aufbauen, wie es die Anleitung verlangt.
            if (!closed) drop();
            throw e;
        }
    }

    boolean pair(String code) throws Exception {
        PhoneProto.Reply reply = call("POST", "/ble/pair", new JSONObject().put("code", code).toString());
        if (reply.status == 200) {
            KeyVault.save(context, new JSONObject(reply.body).getString("key"));
            return true;
        }
        String problem = reply.status == 403 ? L.t("Der Code ist falsch.")
                : reply.status == 409 ? L.t("Am Display ist kein Kopplungsfenster offen.")
                : reply.status == 429 ? L.t("Zu viele Fehlversuche. Öffne die Kopplung am Display neu.")
                : L.t("Das Display antwortet mit Fehler {0}", reply.status);
        throw new IOException(problem);
    }

    /** false: das Display kennt den Schluessel nicht mehr. */
    boolean auth(String key) throws Exception {
        PhoneProto.Reply reply = call("POST", "/ble/auth", new JSONObject().put("key", key).toString());
        if (reply.status == 200) return true;
        if (reply.status == 401) return false;
        throw new IOException(L.t("Anmeldung fehlgeschlagen (Fehler {0})", reply.status));
    }

    private void write(byte[] frame) throws IOException {
        results.clear();
        if (closed) throw new IOException(L.t("Bluetooth-Verbindung getrennt"));
        request.setValue(frame);
        request.setWriteType(BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT);
        if (!gatt.writeCharacteristic(request)) throw new IOException(L.t("Senden fehlgeschlagen"));
        await(5000);
    }

    private void await(long ms) throws IOException {
        try {
            Integer status = results.poll(ms, TimeUnit.MILLISECONDS);
            if (status == null) throw new IOException(L.t("Zeitüberschreitung bei Bluetooth"));
            if (status == 5 || status == 15) {
                throw new IOException(L.t("Verschlüsselung abgelehnt. Entferne „CaravanDisplay“ in den Bluetooth-Einstellungen und versuche es neu."));
            }
            if (status != BluetoothGatt.GATT_SUCCESS) throw new IOException(L.t("Bluetooth-Fehler {0}", status));
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
            throw new IOException(L.t("Abgebrochen"));
        }
    }

    private static void sleep(long ms) throws IOException {
        try {
            Thread.sleep(ms);
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
            throw new IOException(L.t("Abgebrochen"));
        }
    }

    private void drop() {
        boolean was = ready;
        close();
        if (was) lost.run();
    }

    /** Gibt den Platz am Display frei; meldet nichts zurueck. */
    void close() {
        closed = true;
        ready = false;
        session.close();
        results.add(-1);
        BluetoothGatt g = gatt;
        if (g != null) {
            g.disconnect();
            g.close();
        }
    }

    private final BluetoothGattCallback callback = new BluetoothGattCallback() {
        @Override
        public void onConnectionStateChange(BluetoothGatt g, int status, int state) {
            if (state == BluetoothProfile.STATE_CONNECTED && status == BluetoothGatt.GATT_SUCCESS) {
                results.add(BluetoothGatt.GATT_SUCCESS);
            } else if (!closed) {
                results.add(status == 0 ? -1 : status);
                drop();
            }
        }

        @Override
        public void onMtuChanged(BluetoothGatt g, int mtu, int status) {
            if (status == BluetoothGatt.GATT_SUCCESS) session.mtu = mtu;
            results.add(BluetoothGatt.GATT_SUCCESS);
        }

        @Override
        public void onServicesDiscovered(BluetoothGatt g, int status) {
            results.add(status);
        }

        @Override
        public void onDescriptorWrite(BluetoothGatt g, BluetoothGattDescriptor d, int status) {
            results.add(status);
        }

        @Override
        public void onCharacteristicWrite(BluetoothGatt g, BluetoothGattCharacteristic c, int status) {
            results.add(status);
        }

        // Ab Android 13 ruft die neue Fassung von selbst diese auf.
        @Override
        public void onCharacteristicRead(BluetoothGatt g, BluetoothGattCharacteristic c, int status) {
            results.add(status);
        }

        // Ab Android 13 kommt der Wert mit, davor steht er im Merkmal.
        @Override
        public void onCharacteristicChanged(BluetoothGatt g, BluetoothGattCharacteristic c, byte[] value) {
            changed(c, value);
        }

        @Override
        public void onCharacteristicChanged(BluetoothGatt g, BluetoothGattCharacteristic c) {
            changed(c, c.getValue());
        }

        private void changed(BluetoothGattCharacteristic c, byte[] value) {
            if (!WARNINGS.equals(c.getUuid())) {
                session.received(value.clone());
                return;
            }
            Runnable then = warned;
            if (then != null) then.run();
        }
    };
}
