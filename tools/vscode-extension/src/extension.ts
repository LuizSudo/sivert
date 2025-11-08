import * as vscode from 'vscode';
import {
    LanguageClient,
    LanguageClientOptions,
    ServerOptions,
    TransportKind
} from 'vscode-languageclient/node';
import * as path from 'path';
import * as fs from 'fs';

let client: LanguageClient;
let statusBarItem: vscode.StatusBarItem;

export function activate(context: vscode.ExtensionContext) {
    console.log('Sivert Language Support is now active!');

    // Start the language server
    startLanguageServer(context);

    // Register commands
    registerCommands(context);

    // Set up file watchers
    setupFileWatchers(context);

    // Register format on save
    setupFormatOnSave(context);
}

export function deactivate(): Thenable<void> | undefined {
    if (statusBarItem) {
        statusBarItem.dispose();
    }
    if (!client) {
        return undefined;
    }
    return client.stop();
}

function startLanguageServer(context: vscode.ExtensionContext) {
    const config = vscode.workspace.getConfiguration('sivert');
    const serverPath = config.get<string>('languageServer.path', 'sivlsp');
    const serverArgs = config.get<string[]>('languageServer.args', []);

    // Server options
    const serverOptions: ServerOptions = {
        run: {
            command: serverPath,
            args: serverArgs,
            transport: TransportKind.stdio
        },
        debug: {
            command: serverPath,
            args: [...serverArgs, '--debug'],
            transport: TransportKind.stdio
        }
    };

    // Client options
    const clientOptions: LanguageClientOptions = {
        documentSelector: [
            { scheme: 'file', language: 'sivert' }
        ],
        synchronize: {
            fileEvents: vscode.workspace.createFileSystemWatcher('**/*.sv')
        },
        outputChannelName: 'Sivert Language Server',
        traceOutputChannel: vscode.window.createOutputChannel('Sivert Language Server Trace')
    };

    // Create and start the language client
    client = new LanguageClient(
        'sivertLanguageServer',
        'Sivert Language Server',
        serverOptions,
        clientOptions
    );

    // Start the client and server
    client.start().then(() => {
        console.log('Sivert Language Server started successfully');
        
        // Show status in status bar
        const statusBarItem = vscode.window.createStatusBarItem(
            vscode.StatusBarAlignment.Right,
            100
        );
        statusBarItem.text = "$(check) Sivert LSP";
        statusBarItem.tooltip = "Sivert Language Server is running";
        statusBarItem.show();
        
        context.subscriptions.push(statusBarItem);
    }).catch((error) => {
        console.error('Failed to start Sivert Language Server:', error);
        vscode.window.showErrorMessage(
            `Failed to start Sivert Language Server: ${error.message}`
        );
    });

    context.subscriptions.push(client);
}

function registerCommands(context: vscode.ExtensionContext) {
    // Restart Language Server command
    const restartCommand = vscode.commands.registerCommand(
        'sivert.restartLanguageServer',
        async () => {
            if (client) {
                await client.stop();
                startLanguageServer(context);
                vscode.window.showInformationMessage('Sivert Language Server restarted');
            }
        }
    );

    // Show Output Channel command
    const showOutputCommand = vscode.commands.registerCommand(
        'sivert.showOutputChannel',
        () => {
            if (client) {
                client.outputChannel.show();
            }
        }
    );

    // Compile Current File command
    const compileCommand = vscode.commands.registerCommand(
        'sivert.compile',
        async () => {
            const activeEditor = vscode.window.activeTextEditor;
            if (!activeEditor || activeEditor.document.languageId !== 'sivert') {
                vscode.window.showWarningMessage('No Sivert file is currently active');
                return;
            }

            const filePath = activeEditor.document.fileName;
            const terminal = vscode.window.createTerminal('Sivert Compile');
            terminal.sendText(`sivert "${filePath}" -o "${filePath.replace('.sv', '.exe')}"`);
            terminal.show();
        }
    );

    // Run Current File command
    const runCommand = vscode.commands.registerCommand(
        'sivert.run',
        async () => {
            const activeEditor = vscode.window.activeTextEditor;
            if (!activeEditor || activeEditor.document.languageId !== 'sivert') {
                vscode.window.showWarningMessage('No Sivert file is currently active');
                return;
            }

            const filePath = activeEditor.document.fileName;
            const exePath = filePath.replace('.sv', '.exe');
            
            // First compile, then run
            const terminal = vscode.window.createTerminal('Sivert Run');
            terminal.sendText(`sivert "${filePath}" -o "${exePath}" && "${exePath}"`);
            terminal.show();
        }
    );

    context.subscriptions.push(
        restartCommand,
        showOutputCommand,
        compileCommand,
        runCommand
    );
}

function setupFileWatchers(context: vscode.ExtensionContext) {
    // Watch for configuration changes
    const configWatcher = vscode.workspace.onDidChangeConfiguration((event) => {
        if (event.affectsConfiguration('sivert')) {
            vscode.window.showInformationMessage(
                'Sivert configuration changed. Restart the language server to apply changes.',
                'Restart'
            ).then((selection) => {
                if (selection === 'Restart') {
                    vscode.commands.executeCommand('sivert.restartLanguageServer');
                }
            });
        }
    });

    // Watch for Sivert file changes
    const fileWatcher = vscode.workspace.createFileSystemWatcher('**/*.sv');
    
    fileWatcher.onDidCreate((uri) => {
        console.log(`Sivert file created: ${uri.fsPath}`);
    });
    
    fileWatcher.onDidChange((uri) => {
        console.log(`Sivert file changed: ${uri.fsPath}`);
    });
    
    fileWatcher.onDidDelete((uri) => {
        console.log(`Sivert file deleted: ${uri.fsPath}`);
    });

    context.subscriptions.push(configWatcher, fileWatcher);
}

// Additional utility functions
export function getSivertConfiguration(): vscode.WorkspaceConfiguration {
    return vscode.workspace.getConfiguration('sivert');
}

export function isSivertFile(document: vscode.TextDocument): boolean {
    return document.languageId === 'sivert' || document.fileName.endsWith('.sv');
}

export function getCurrentSivertDocument(): vscode.TextDocument | undefined {
    const activeEditor = vscode.window.activeTextEditor;
    if (activeEditor && isSivertFile(activeEditor.document)) {
        return activeEditor.document;
    }
    return undefined;
}

function setupFormatOnSave(context: vscode.ExtensionContext) {
    const formatOnSaveWatcher = vscode.workspace.onWillSaveTextDocument(async (event) => {
        const config = vscode.workspace.getConfiguration('sivert');
        const formatOnSave = config.get<boolean>('formatOnSave', true);
        const formatEnable = config.get<boolean>('format.enable', true);

        if (formatOnSave && formatEnable && event.document.languageId === 'sivert') {
            await vscode.commands.executeCommand('editor.action.formatDocument');
        }
    });

    context.subscriptions.push(formatOnSaveWatcher);
}
