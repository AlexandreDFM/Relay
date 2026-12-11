// Lets an Android release build talk to a local server over ws:// for the
// end-to-end tests. Only applied when the app is built with RELAY_E2E=1 (see
// app.config.js): store builds keep Android's default and need wss://.
const { withAndroidManifest } = require("expo/config-plugins");

module.exports = function withCleartextForE2E(config) {
    return withAndroidManifest(config, (mod) => {
        const application = mod.modResults.manifest.application?.[0];
        if (application) application.$["android:usesCleartextTraffic"] = "true";
        return mod;
    });
};
