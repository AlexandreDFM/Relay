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
        passwordTooShort: "The password needs at least {count} characters",
        rateLimited: "Too many attempts, wait a moment before trying again",
        sessionExpired: "Your session has expired, please log in again",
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
        message: "Send a message to {name}",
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
        delete: "Delete",
        deleteConfirm: "Delete this message for everyone?",
        actionFailed: "Action failed",
        loadingOlder: "Loading older messages…",
        unknownChat: "This conversation does not exist or you left it",
        sendFailed: "Message not sent",
    },
    servers: {
        newTitle: "New server",
        createTitle: "Create a server",
        name: "Server name",
        create: "Create",
        joinTitle: "Join a server",
        code: "Invite code",
        join: "Join",
        invalidCode: "This invite code is not valid or has expired",
        notFound: "This server does not exist or you left it",
        settings: "Server settings",
        inviteTitle: "Invite people",
        createInvite: "Create an invite code",
        inviteCode: "Invite code: {code}",
        share: "Share",
        shareMessage: "Join my server {name} on Relay with the invite code {code}",
        channels: "Channels",
        channelName: "New channel name",
        addChannel: "Add",
        deleteChannelConfirm: "Delete #{name} and its messages?",
        members: "Members",
        owner: "Owner",
        admin: "Admin",
        member: "Member",
        makeAdmin: "Make admin",
        removeAdmin: "Remove admin",
        remove: "Remove",
        removeConfirm: "Remove {name} from the server?",
        leave: "Leave the server",
        leaveConfirm: "Leave {name}?",
        delete: "Delete the server",
        deleteConfirm: "Delete {name}, its channels and messages for everyone?",
        forbidden: "You are not allowed to do that",
        failed: "Action failed",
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
        chats: "Open the Chats tab to see your conversations; scroll up to load older messages. Long-press one of your messages (or use the icons on the web) to edit or delete it.",
        presence: "The Home tab shows who is online right now. Tap someone to start a private conversation.",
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
        passwordTooShort: "Le mot de passe doit faire au moins {count} caractères",
        rateLimited: "Trop de tentatives, patientez un instant avant de réessayer",
        sessionExpired: "Votre session a expiré, reconnectez-vous",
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
        message: "Envoyer un message à {name}",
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
        delete: "Supprimer",
        deleteConfirm: "Supprimer ce message pour tout le monde ?",
        actionFailed: "Action impossible",
        loadingOlder: "Chargement des messages précédents…",
        unknownChat: "Cette conversation n'existe pas ou vous l'avez quittée",
        sendFailed: "Message non envoyé",
    },
    servers: {
        newTitle: "Nouveau serveur",
        createTitle: "Créer un serveur",
        name: "Nom du serveur",
        create: "Créer",
        joinTitle: "Rejoindre un serveur",
        code: "Code d'invitation",
        join: "Rejoindre",
        invalidCode: "Ce code d'invitation n'est pas valide ou a expiré",
        notFound: "Ce serveur n'existe pas ou vous l'avez quitté",
        settings: "Réglages du serveur",
        inviteTitle: "Inviter des personnes",
        createInvite: "Créer un code d'invitation",
        inviteCode: "Code d'invitation : {code}",
        share: "Partager",
        shareMessage: "Rejoins mon serveur {name} sur Relay avec le code d'invitation {code}",
        channels: "Salons",
        channelName: "Nom du nouveau salon",
        addChannel: "Ajouter",
        deleteChannelConfirm: "Supprimer #{name} et ses messages ?",
        members: "Membres",
        owner: "Propriétaire",
        admin: "Admin",
        member: "Membre",
        makeAdmin: "Nommer admin",
        removeAdmin: "Retirer admin",
        remove: "Retirer",
        removeConfirm: "Retirer {name} du serveur ?",
        leave: "Quitter le serveur",
        leaveConfirm: "Quitter {name} ?",
        delete: "Supprimer le serveur",
        deleteConfirm: "Supprimer {name}, ses salons et ses messages pour tout le monde ?",
        forbidden: "Vous n'avez pas le droit de faire ça",
        failed: "Action impossible",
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
        chats: "Ouvrez l'onglet Discussions pour voir vos conversations ; remontez pour charger les messages précédents. Appuyez longuement sur un de vos messages (ou utilisez les icônes sur le web) pour le modifier ou le supprimer.",
        presence: "L'onglet Accueil indique qui est en ligne. Touchez une personne pour lui écrire en privé.",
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
