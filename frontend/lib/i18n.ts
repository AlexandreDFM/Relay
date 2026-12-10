import { type Language } from "@/lib/language";
import { usePreferences } from "@/store/preferences";

export { deviceLanguage, languages, localeOf, type Language } from "@/lib/language";

const en = {
    common: {
        cancel: "Cancel",
        confirm: "Confirm",
        save: "Save",
        you: "You",
    },
    connection: {
        connecting: "Connecting to the server…",
        offline: "Server unreachable, retrying…",
    },
    auth: {
        tagline: "Real-time messaging",
        username: "Username",
        password: "Password",
        confirmPassword: "Confirm password",
        login: "Log in",
        register: "Create account",
        noAccount: "No account yet?",
        signUp: "Sign up",
        haveAccount: "Already have an account?",
        signIn: "Log in",
        rememberMe: "Stay signed in on this device",
        passwordsDontMatch: "Passwords do not match",
        invalidCredentials: "Wrong username or password",
        nameTaken: "This username is already taken",
        failed: "Something went wrong, please try again",
    },
    tabs: {
        home: "Home",
        chats: "Chats",
        profile: "Profile",
        settings: "Settings",
    },
    home: {
        online: "Online",
        offline: "Offline",
        servers: "Servers",
        noServers: "You have not joined any server yet",
        members: "{count} member(s)",
        nobody: "Nobody here",
    },
    chats: {
        title: "Chats",
        empty: "No conversation yet",
        noMessages: "No messages yet, say hi!",
        placeholder: "Type a message",
        send: "Send",
        editing: "Editing message",
        edited: "edited",
        edit: "Edit",
        unknownChat: "This conversation does not exist or you left it",
        sendFailed: "Message not sent",
    },
    profile: {
        online: "Online",
        offline: "Offline",
        servers: "Servers",
        chats: "Chats",
    },
    settings: {
        appearance: "Appearance",
        themeSystem: "System",
        themeLight: "Light",
        themeDark: "Dark",
        language: "Language",
        account: "Account",
        signedInAs: "Signed in as {name}",
        logout: "Log out",
        logoutConfirm: "Do you want to log out?",
        server: "Server",
        status: "Status",
    },
    notifications: {
        title: "Notifications",
        empty: "No new notifications",
        clear: "Clear all",
        newMessage: "New message from {name}",
    },
    help: {
        title: "Help",
        intro: "Relay lets you chat in real time in private conversations and server channels.",
        chats: "Open the Chats tab to see your conversations. Long-press one of your messages (or use the pencil on the web) to edit it.",
        presence: "The Home tab shows who is online right now.",
        offline: "If the connection drops, Relay reconnects on its own and refreshes your conversations.",
    },
    notFound: {
        title: "This screen does not exist",
        goHome: "Back to home",
    },
};

export type Dictionary = typeof en;

const fr: Dictionary = {
    common: {
        cancel: "Annuler",
        confirm: "Confirmer",
        save: "Enregistrer",
        you: "Vous",
    },
    connection: {
        connecting: "Connexion au serveur…",
        offline: "Serveur injoignable, nouvelle tentative…",
    },
    auth: {
        tagline: "Messagerie en temps réel",
        username: "Nom d'utilisateur",
        password: "Mot de passe",
        confirmPassword: "Confirmer le mot de passe",
        login: "Se connecter",
        register: "Créer un compte",
        noAccount: "Pas encore de compte ?",
        signUp: "S'inscrire",
        haveAccount: "Déjà un compte ?",
        signIn: "Se connecter",
        rememberMe: "Rester connecté sur cet appareil",
        passwordsDontMatch: "Les mots de passe ne correspondent pas",
        invalidCredentials: "Nom d'utilisateur ou mot de passe incorrect",
        nameTaken: "Ce nom d'utilisateur est déjà pris",
        failed: "Une erreur est survenue, réessayez",
    },
    tabs: {
        home: "Accueil",
        chats: "Discussions",
        profile: "Profil",
        settings: "Réglages",
    },
    home: {
        online: "En ligne",
        offline: "Hors ligne",
        servers: "Serveurs",
        noServers: "Vous n'avez rejoint aucun serveur",
        members: "{count} membre(s)",
        nobody: "Personne ici",
    },
    chats: {
        title: "Discussions",
        empty: "Aucune conversation pour le moment",
        noMessages: "Aucun message, lancez la discussion !",
        placeholder: "Écrire un message",
        send: "Envoyer",
        editing: "Modification du message",
        edited: "modifié",
        edit: "Modifier",
        unknownChat: "Cette conversation n'existe pas ou vous l'avez quittée",
        sendFailed: "Message non envoyé",
    },
    profile: {
        online: "En ligne",
        offline: "Hors ligne",
        servers: "Serveurs",
        chats: "Discussions",
    },
    settings: {
        appearance: "Apparence",
        themeSystem: "Système",
        themeLight: "Clair",
        themeDark: "Sombre",
        language: "Langue",
        account: "Compte",
        signedInAs: "Connecté en tant que {name}",
        logout: "Se déconnecter",
        logoutConfirm: "Voulez-vous vous déconnecter ?",
        server: "Serveur",
        status: "État",
    },
    notifications: {
        title: "Notifications",
        empty: "Aucune nouvelle notification",
        clear: "Tout effacer",
        newMessage: "Nouveau message de {name}",
    },
    help: {
        title: "Aide",
        intro: "Relay permet de discuter en temps réel, en privé ou dans les salons d'un serveur.",
        chats: "Ouvrez l'onglet Discussions pour voir vos conversations. Appuyez longuement sur un de vos messages (ou sur le crayon sur le web) pour le modifier.",
        presence: "L'onglet Accueil indique qui est en ligne.",
        offline: "Si la connexion tombe, Relay se reconnecte tout seul et met à jour vos conversations.",
    },
    notFound: {
        title: "Cet écran n'existe pas",
        goHome: "Retour à l'accueil",
    },
};

export const dictionaries: Record<Language, Dictionary> = { en, fr };

type Leaves<T, P extends string = ""> = {
    [K in keyof T & string]: T[K] extends string ? `${P}${K}` : Leaves<T[K], `${P}${K}.`>;
}[keyof T & string];

export type TranslationKey = Leaves<Dictionary>;

export function translate(language: Language, key: TranslationKey, params?: Record<string, string | number>): string {
    const value = key
        .split(".")
        .reduce<unknown>((node, part) => (node as Record<string, unknown>)?.[part], dictionaries[language]);
    let text = typeof value === "string" ? value : key;
    if (params) for (const [name, param] of Object.entries(params)) text = text.replaceAll(`{${name}}`, String(param));
    return text;
}

/** Returns a translation function bound to the current language. */
export function useT() {
    const language = usePreferences((state) => state.language);
    return (key: TranslationKey, params?: Record<string, string | number>) => translate(language, key, params);
}
