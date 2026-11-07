#include "console.h"
#include <windows.h>
#include <iostream>
#include <filesystem>
namespace {
    void enableANSI() {
        HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
        DWORD mode = 0;
        GetConsoleMode(hOut, &mode);
        mode |= ENABLE_VIRTUAL_TERMINAL_PROCESSING;
        SetConsoleMode(hOut, mode);
    }

}

namespace Console {
    static int errors = 0;

    constexpr const char* reset = "\033[0m";
    constexpr const char* bold = "\033[1m";
    constexpr const char* red = "\033[31m";
    constexpr const char* f = "\033[48;2;R;G;Bm";

    std::string buildPrompt(const std::string& activeApp, const SystemState& systemState, User* currentUser) {
    const std::string cwdName = g_kernel ? g_kernel->currentPathLabel() : "/";

    if(systemState == SystemState::LOGGED_OUT && activeApp.empty()) {                                                               //.......................................................................................................
        return "\033[35m@jojOS:\033[0m\033[33m" + cwdName + "\033[31m$\033[0m ";                                                    //
    }                                                                                                                               //
    else if(systemState == SystemState::LOGGED_OUT && !activeApp.empty()) {                                                         //                    activeApp state for not logged user
        return "\033[32m:" + activeApp + "\033[0m\033[33m" + cwdName + "\033[31m$\033[0m ";                                         // 
    }                                                                                                                               //
    else if(systemState == SystemState::USER && activeApp.empty()) {                                                                //.......................................................................................................
        return "\033[36m" + g_kernel->currentUsername() + "\033[35m@jojOS:\033[0m\033[33m" + cwdName + "\033[31m$\033[0m ";         //
    }                                                                                                                               //
    else if(systemState == SystemState::USER && !activeApp.empty()) {                                                               //        activeApp state for logged user
        return "\033[36m" + g_kernel->currentUsername() + "\033[32m" + activeApp +"\033[0m\033[33m/" + cwdName + "/\033[31m$\033[0m ";//
    }                                                                                                                               //.....................................................................
    else if(systemState == SystemState::GUEST){                                                                                     //
        return "\033[36m" + g_kernel->currentUsername() + "\033[35m@jojOS:\033[0m\033[33m" + cwdName + "\033[31m$\033[0m ";         //        Guest do not open the apps
    }                                                                                                                               //.....................................................................
    else if(systemState == SystemState::ROOT && activeApp.empty()) {
        return "\033[33m" + g_kernel->currentUsername() + "\033[35m@jojOS:\033[0m\033[33m" + cwdName + "\033[31m#\033[0m ";
    }
    else if(systemState == SystemState::ROOT && !activeApp.empty()) {
        return "\033[33m" + g_kernel->currentUsername() + "\033[32m" + activeApp + "\033[0m\033[33m" + cwdName + "\033[31m#\033[0m ";
    }
    else if(systemState == SystemState::ADMIN && activeApp.empty()){                                                                //
    return "\033[31m" + g_kernel->currentUsername() + "\033[35m@jojOS:\033[0m\033[33m" + cwdName + "\033[31m$\033[0m ";             //
    }                                                                                                                               //        activeApp state for admins
    else if (systemState == SystemState::ADMIN && !activeApp.empty()) {                                                             //
        return "\033[36m" + g_kernel->currentUsername() + "\033[32m" + activeApp +"\033[0m\033[33m" + cwdName + "\033[31m$\033[0m ";//
    }                                                                                                                               //.....................................................................
    else {                                                                                                                          //
        return "\033[35m@jojOS__unresolvedprompt:\033[0m\033[33m/\033[31m$\033[0m ";                                                //        <unresolved prompt>
    }                                                                                                                               //.....................................................................
}

    void init() {
        enableANSI();
    }

    void clear() {
        std::cout << "\033[2J\033[H";
    }

    void print(const std::string& text) {
        std::cout << text;
    }

    void println(const std::string& text) {
        std::cout << text << "\n";
    }

    int errorCount() {
        return errors;
    }
    
    void errormsg(const std::string& type, const std::string& text) {
        ++errors;
        std::cout<< bold << type + " " << reset;
        std::cout << "\033[31mERROR: " << text << "\033[0m\n";
    }
    
    void titlebar(const std::string& title) {
        Console::clear();
        Console::println("\033[36mJOJO OS " + std::string(kProgramVersion) + "\033[0m");
        Console::println("Type 'help' to begin\n");
    }
    void colortxt(const std::string& text, const std::string& color) {
        std::string colorCode;
        if (color == "red") colorCode = "\033[31m";
        else if (color == "green") colorCode = "\033[32m";
        else if (color == "yellow") colorCode = "\033[33m";
        else if (color == "blue") colorCode = "\033[34m";
        else if (color == "magenta") colorCode = "\033[35m";
        else if (color == "cyan") colorCode = "\033[36m";
        else colorCode = "\033[0m"; // default

        std::cout << colorCode << text << "\033[0m";
    }
}
