#include "HelpCommand.hpp"

namespace darauble {

void HelpCommand::show(int argc, char* argv[]) {
    std::cout << "Usage: " << argv[0] << " show|set|replace|convert <command> [--switches] <files>" << std::endl;
    std::cout << "       " << argv[0] << " <action> <command> help   (or --help, -h) for the command's help" << std::endl;
    std::cout << std::endl;
    std::cout << "Optional and mode-selecting arguments are given as --switches, e.g." << std::endl;
    std::cout << "  " << argv[0] << " show message --messages session --fields \"timestamp|start_time\" activity.fit" << std::endl;
    std::cout << "  " << argv[0] << " show activities --meta --fields \"name|total_distance\" ~/activities" << std::endl;
    std::cout << std::endl;
    
    if (actionMap) {
        std::cout << "Actions and commands:" << std::endl;

        for (const auto& [key, value] : actionMap->get()) {
            

            std::cout << "  " << key << std::endl;
    
            for (const auto& [subkey, subvalue] : value) {
                std::cout << "    " << subkey << " - " << subvalue.description() << std::endl;
            }
        }
    }
}

void HelpCommand::help(int argc, char* argv[]) {
    std::cout << "Usage: " << std::endl
        << "  " << argv[0] << " show help" << std::endl;

}

const std::string HelpCommand::description() {
    return "show help for commands";
}

} // namespace darauble
