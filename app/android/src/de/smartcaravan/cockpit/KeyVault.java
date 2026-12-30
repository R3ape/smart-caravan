package de.smartcaravan.cockpit;

import android.content.Context;
import android.content.SharedPreferences;
import android.security.keystore.KeyGenParameterSpec;
import android.security.keystore.KeyProperties;
import android.util.Base64;

import java.nio.charset.StandardCharsets;
import java.security.KeyStore;

import javax.crypto.Cipher;
import javax.crypto.KeyGenerator;
import javax.crypto.SecretKey;
import javax.crypto.spec.GCMParameterSpec;

/** Der Bluetooth-Schluessel dieses Handys, verschluesselt mit einem Schluessel aus dem Android Keystore. */
final class KeyVault {
    private static final String ALIAS = "caravan-ble";

    private KeyVault() {
    }

    private static SharedPreferences prefs(Context context) {
        return context.getSharedPreferences("ble", Context.MODE_PRIVATE);
    }

    static boolean paired(Context context) {
        return prefs(context).contains("key");
    }

    static String address(Context context) {
        return prefs(context).getString("address", null);
    }

    static void address(Context context, String value) {
        prefs(context).edit().putString("address", value).apply();
    }

    static void save(Context context, String key) throws Exception {
        Cipher cipher = Cipher.getInstance("AES/GCM/NoPadding");
        cipher.init(Cipher.ENCRYPT_MODE, master());
        byte[] sealed = cipher.doFinal(key.getBytes(StandardCharsets.UTF_8));
        prefs(context).edit()
                .putString("key", Base64.encodeToString(sealed, Base64.NO_WRAP))
                .putString("iv", Base64.encodeToString(cipher.getIV(), Base64.NO_WRAP))
                .apply();
    }

    /** null, wenn nicht gekoppelt oder der Eintrag nicht mehr lesbar ist. */
    static String load(Context context) {
        try {
            Cipher cipher = Cipher.getInstance("AES/GCM/NoPadding");
            cipher.init(Cipher.DECRYPT_MODE, master(), new GCMParameterSpec(128,
                    Base64.decode(prefs(context).getString("iv", ""), Base64.NO_WRAP)));
            return new String(cipher.doFinal(Base64.decode(prefs(context).getString("key", ""), Base64.NO_WRAP)),
                    StandardCharsets.UTF_8);
        } catch (Exception e) {
            return null;
        }
    }

    static void forget(Context context) {
        prefs(context).edit().clear().apply();
    }

    private static SecretKey master() throws Exception {
        KeyStore store = KeyStore.getInstance("AndroidKeyStore");
        store.load(null);
        if (store.containsAlias(ALIAS)) return (SecretKey) store.getKey(ALIAS, null);
        KeyGenerator generator = KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES, "AndroidKeyStore");
        generator.init(new KeyGenParameterSpec.Builder(ALIAS,
                KeyProperties.PURPOSE_ENCRYPT | KeyProperties.PURPOSE_DECRYPT)
                .setBlockModes(KeyProperties.BLOCK_MODE_GCM)
                .setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE)
                .build());
        return generator.generateKey();
    }
}
