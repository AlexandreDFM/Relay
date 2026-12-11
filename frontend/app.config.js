// Extends app.json. RELAY_E2E=1 builds the app for the end-to-end tests in e2e/.
module.exports = ({ config }) =>
    process.env.RELAY_E2E === "1"
        ? { ...config, plugins: [...(config.plugins ?? []), "./plugins/withCleartextForE2E"] }
        : config;
