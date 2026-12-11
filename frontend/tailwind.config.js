/** @type {import('tailwindcss').Config} */
module.exports = {
    content: ["./app/**/*.{js,jsx,ts,tsx}", "./components/**/*.{js,jsx,ts,tsx}"],
    darkMode: "class",
    presets: [require("nativewind/preset")],
    theme: {
        extend: {
            colors: {
                brand: {
                    50: "#eef6ff",
                    100: "#d9eaff",
                    500: "#2f80ed",
                    600: "#1f6fdc",
                    700: "#1a5bb5",
                },
            },
        },
    },
    plugins: [],
};
