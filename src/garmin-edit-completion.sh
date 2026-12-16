#!/bin/bash

# Complete the `garmin-edit` command with its subcommands and file paths.

_garmin_edit_completion() {
    local cur prev opts subopts action command
    COMPREPLY=()
    cur="${COMP_WORDS[COMP_CWORD]}"
    prev="${COMP_WORDS[COMP_CWORD-1]}"

    # Get action and command if they exist
    if [ ${COMP_CWORD} -ge 2 ]; then
        action="${COMP_WORDS[1]}"
    fi
    if [ ${COMP_CWORD} -ge 3 ]; then
        command="${COMP_WORDS[2]}"
    fi

    # First level options: convert, replace, set, show
    opts="convert replace set show"

    # Handle completions based on word position
    case "${COMP_CWORD}" in
        1)
            # First argument: action (convert, replace, set, show)
            COMPREPLY=( $(compgen -W "${opts}" -- ${cur}) )
            return 0
            ;;
        2)
            # Second argument: command (depends on action)
            case "${action}" in
                convert)
                    subopts="gpx course tcx"
                    COMPREPLY=( $(compgen -W "${subopts}" -- ${cur}) )
                    return 0
                    ;;
                replace)
                    subopts="compress gpx product shorter sport"
                    COMPREPLY=( $(compgen -W "${subopts}" -- ${cur}) )
                    return 0
                    ;;
                set)
                    subopts="course raw timestamp"
                    COMPREPLY=( $(compgen -W "${subopts}" -- ${cur}) )
                    return 0
                    ;;
                show)
                    subopts="activities distance gpx help message product raw timestamp"
                    COMPREPLY=( $(compgen -W "${subopts}" -- ${cur}) )
                    return 0
                    ;;
            esac
            ;;
        *)
            # Third argument and beyond: --switches and positional files.
            local switches="" valueSwitches="" pairSwitches="" kinds=""

            case "${action} ${command}" in
                "show activities")
                    switches="--meta --fields --details --list-fields --help"
                    valueSwitches="--fields -f"
                    kinds="fitdir"
                    ;;
                "show distance"|"show product"|"show raw"|"show timestamp")
                    switches="--help"
                    kinds="fit"
                    ;;
                "show gpx")
                    switches="--distance --help"
                    kinds="gpx"
                    ;;
                "show message")
                    switches="--offset --raw --degrees --messages --fields --help"
                    valueSwitches="--messages -m --fields -f"
                    kinds="fit"
                    ;;
                "set raw")
                    switches="--type --offset --value --help"
                    valueSwitches="--type -t --offset -o --value -v"
                    kinds="fit fit"
                    ;;
                "set timestamp")
                    switches="--time --help"
                    valueSwitches="--time -t"
                    kinds="fit fit"
                    ;;
                "set course"|"convert course")
                    switches="--lap --speed --gpx-timestamp --help"
                    valueSwitches="--lap -l --speed -s"
                    kinds="gpx fit"
                    ;;
                "convert gpx")
                    switches="--help"
                    kinds="fit gpx"
                    ;;
                "convert tcx")
                    switches="--sport --sub-sport --help"
                    valueSwitches="--sport -s --sub-sport -u"
                    kinds="tcx fit"
                    ;;
                "replace compress")
                    switches="--help"
                    kinds="rawfit..."   # any number of .fit files
                    ;;
                "replace gpx")
                    # --move takes two values (LAT LON); see pairSwitches below.
                    switches="--session --advanced --move --help"
                    valueSwitches="--move -m"
                    pairSwitches="--move -m"
                    kinds="fit gpx fit"
                    ;;
                "replace product")
                    switches="--from --to --help"
                    valueSwitches="--from -f --to -t"
                    kinds="fit fit"
                    ;;
                "replace shorter")
                    switches="--start --end --help"
                    valueSwitches="--start -s --end -e"
                    kinds="fit fit"
                    ;;
                "replace sport")
                    switches="--sport --sub-sport --help"
                    valueSwitches="--sport -s --sub-sport -u"
                    kinds="fit fit"
                    ;;
                *)
                    return 0
                    ;;
            esac

            # Second value of a two-value switch (--move LAT LON).
            if (( COMP_CWORD >= 2 )) && [[ -n "${pairSwitches}" && " ${pairSwitches} " == *" ${COMP_WORDS[COMP_CWORD-2]} "* ]]; then
                return 0
            fi

            # Value of a switch.
            if [[ " ${valueSwitches} " == *" ${prev} "* ]]; then
                if [ "${action} ${command}" = "set raw" ] && [[ "${prev}" == "--type" || "${prev}" == "-t" ]]; then
                    COMPREPLY=( $(compgen -W "u8 u16 u32 s" -- "${cur}") )
                fi
                return 0
            fi

            if [[ "${cur}" == -* ]]; then
                COMPREPLY=( $(compgen -W "${switches}" -- "${cur}") )
                return 0
            fi

            # Which positional argument is being completed (switch values skipped).
            local i word position=0
            for (( i=3; i < COMP_CWORD; i++ )); do
                word="${COMP_WORDS[i]}"
                if [[ -n "${pairSwitches}" && " ${pairSwitches} " == *" ${word} "* ]]; then
                    (( i += 2 ))
                elif [[ " ${valueSwitches} " == *" ${word} "* ]]; then
                    (( i++ ))
                elif [[ "${word}" != -* ]]; then
                    (( position++ ))
                fi
            done

            local kindArray=( ${kinds} )
            local kind="${kindArray[position]}"
            # A last kind ending with "..." repeats for all further positions.
            local lastKind="${kindArray[${#kindArray[@]}-1]}"
            if [[ -z "${kind}" && "${lastKind}" == *... ]]; then
                kind="${lastKind}"
            fi
            case "${kind%...}" in
                fit)    COMPREPLY=( $(compgen -f -X '!*.fit' -- "${cur}") $(compgen -f -X '!*.fit.7z' -- "${cur}") $(compgen -d -- "${cur}") ) ;;
                rawfit) COMPREPLY=( $(compgen -f -X '!*.fit' -- "${cur}") $(compgen -d -- "${cur}") ) ;;
                gpx)    COMPREPLY=( $(compgen -f -X '!*.gpx' -- "${cur}") $(compgen -d -- "${cur}") ) ;;
                tcx)    COMPREPLY=( $(compgen -f -X '!*.tcx' -- "${cur}") $(compgen -d -- "${cur}") ) ;;
                fitdir) COMPREPLY=( $(compgen -f -X '!*.fit' -- "${cur}") $(compgen -f -X '!*.fit.7z' -- "${cur}") $(compgen -d -- "${cur}") ) ;;
            esac
            return 0
            ;;
    esac

    # Default: no completion
    return 0
}

complete -F _garmin_edit_completion garmin-edit