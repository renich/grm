#!/usr/bin/bash
# Bash completion script for grm (Group & Telegram Manager CLI)
# Generated dynamically by introspection of CommandRegistry

_grm_completions() {
  local cur prev words cword
  _init_completion || return

  local global_opts="-h --help -H --help=all -V --version -v --verbose -d --debug -q --quiet -c --config --profile -T --test-dc --dry-run -F --format -p -P --pretty --fields -N --name-format -u --username --full-name --color --no-color"
  local commands="auth login logout config doctor chat msg topic file folder search story status completion"

  local cmd_idx=0
  local i=1
  while [[ ${i} -lt ${cword} ]]; do
    case "${words[i]}" in
      -c|--config|--profile|-F|--format|--fields|-N|--name-format|--color)
        ((i+=2))
        ;;
      -*)
        ((i++))
        ;;
      *)
        cmd_idx=${i}
        break
        ;;
    esac
  done

  if [[ ${cmd_idx} -eq 0 ]]; then
    if [[ "${cur}" == -* ]]; then
      COMPREPLY=($(compgen -W "${global_opts}" -- "${cur}"))
    else
      COMPREPLY=($(compgen -W "${commands}" -- "${cur}"))
    fi
    return 0
  fi

  local command="${words[cmd_idx]}"
  local sub_idx=$((cmd_idx + 1))

  case "${command}" in
    auth)
      if [[ ${cword} -eq ${sub_idx} ]]; then
        if [[ "${cur}" == -* ]]; then
          COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
        else
          COMPREPLY=($(compgen -W "whoami login logout" -- "${cur}"))
        fi
      elif [[ "${words[sub_idx]}" == "whoami" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "login" ]]; then
        COMPREPLY=($(compgen -W "-h --help -p --phone -k --code -q --qr --password-file --password-stdin" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "logout" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      fi
      ;;
    login)
      COMPREPLY=($(compgen -W "-h --help -p --phone -k --code -q --qr --password-file --password-stdin" -- "${cur}"))
      ;;
    logout)
      COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      ;;
    config)
      if [[ ${cword} -eq ${sub_idx} ]]; then
        if [[ "${cur}" == -* ]]; then
          COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
        else
          COMPREPLY=($(compgen -W "init path get set" -- "${cur}"))
        fi
      elif [[ "${words[sub_idx]}" == "init" ]]; then
        COMPREPLY=($(compgen -W "-h --help --api-id --api-hash --profile --format --color --force" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "path" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "get" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "set" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      fi
      ;;
    doctor)
      COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      ;;
    chat)
      if [[ ${cword} -eq ${sub_idx} ]]; then
        if [[ "${cur}" == -* ]]; then
          COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
        else
          COMPREPLY=($(compgen -W "ls create info set-title set-desc pin unpin delete leave archive unarchive mute unmute unread" -- "${cur}"))
        fi
      elif [[ "${words[sub_idx]}" == "ls" ]]; then
        COMPREPLY=($(compgen -W "-h --help -n --limit -S --since -U --until -f --filter --sender -F --folder --archived --unread --sort -r --reverse" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "create" ]]; then
        COMPREPLY=($(compgen -W "-h --help --private --public --forum -d --description" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "info" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "set-title" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "set-desc" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "pin" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "unpin" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "delete" ]]; then
        COMPREPLY=($(compgen -W "-h --help --revoke" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "leave" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "archive" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "unarchive" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "mute" ]]; then
        COMPREPLY=($(compgen -W "-h --help --for --duration" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "unmute" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "unread" ]]; then
        COMPREPLY=($(compgen -W "-h --help --clear --read --unread" -- "${cur}"))
      fi
      ;;
    msg)
      if [[ ${cword} -eq ${sub_idx} ]]; then
        if [[ "${cur}" == -* ]]; then
          COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
        else
          COMPREPLY=($(compgen -W "ls send forward info edit search export pin unpin delete react reactions scheduled read draft link" -- "${cur}"))
        fi
      elif [[ "${words[sub_idx]}" == "ls" ]]; then
        COMPREPLY=($(compgen -W "-h --help -t --topic -n --limit -S --since -U --until -f --filter --sender --has-media --unread -r --reverse --sort" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "send" ]]; then
        COMPREPLY=($(compgen -W "-h --help -a -A --attach --attachment -m --media -T --type --media-type -C --caption --parse-mode --stdin --batch --silent --protect --spoiler --ttl --once --caption-above --schedule -t --topic -r --reply-to" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "forward" ]]; then
        COMPREPLY=($(compgen -W "-h --help -f --from --to -t --topic -c --copy --remove-caption --silent --schedule" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "info" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "edit" ]]; then
        COMPREPLY=($(compgen -W "-h --help -C --caption --media -T --type --media-type --parse-mode --schedule --caption-above --spoiler --ttl --once --stdin" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "search" ]]; then
        COMPREPLY=($(compgen -W "-h --help -q --query -t --topic -S --since -f --filter --sender -n --limit" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "export" ]]; then
        COMPREPLY=($(compgen -W "-h --help -f --format -o --output -t --topic -n --limit" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "pin" ]]; then
        COMPREPLY=($(compgen -W "-h --help --silent --only-for-self --self" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "unpin" ]]; then
        COMPREPLY=($(compgen -W "-h --help -a --all" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "delete" ]]; then
        COMPREPLY=($(compgen -W "-h --help -e --for-everyone" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "react" ]]; then
        COMPREPLY=($(compgen -W "-h --help --remove --big --custom-emoji" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "reactions" ]]; then
        COMPREPLY=($(compgen -W "-h --help -n --limit --emoji --offset" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "scheduled" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "read" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "draft" ]]; then
        COMPREPLY=($(compgen -W "-h --help -t --topic -r --reply-to --parse-mode --stdin --clear" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "link" ]]; then
        COMPREPLY=($(compgen -W "-h --help --thread -t --topic --album" -- "${cur}"))
      fi
      ;;
    topic)
      if [[ ${cword} -eq ${sub_idx} ]]; then
        if [[ "${cur}" == -* ]]; then
          COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
        else
          COMPREPLY=($(compgen -W "ls create info edit close reopen pin unpin delete link" -- "${cur}"))
        fi
      elif [[ "${words[sub_idx]}" == "ls" ]]; then
        COMPREPLY=($(compgen -W "-h --help -n --limit -S --since -U --until -f --filter --unread --sort -r --reverse" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "create" ]]; then
        COMPREPLY=($(compgen -W "-h --help -e --emoji --icon --icon-color" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "info" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "edit" ]]; then
        COMPREPLY=($(compgen -W "-h --help -e --emoji --icon --name" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "close" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "reopen" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "pin" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "unpin" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "delete" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "link" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      fi
      ;;
    file)
      if [[ ${cword} -eq ${sub_idx} ]]; then
        if [[ "${cur}" == -* ]]; then
          COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
        else
          COMPREPLY=($(compgen -W "get info upload" -- "${cur}"))
        fi
      elif [[ "${words[sub_idx]}" == "get" ]]; then
        COMPREPLY=($(compgen -W "-h --help -a --all -A -o --output -t --topic -n --limit --type" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "info" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "upload" ]]; then
        COMPREPLY=($(compgen -W "-h --help -m --media -T --type --media-type -C --caption -t --topic -r --reply-to --parse-mode --spoiler --ttl --once --caption-above --silent --protect" -- "${cur}"))
      fi
      ;;
    folder)
      if [[ ${cword} -eq ${sub_idx} ]]; then
        if [[ "${cur}" == -* ]]; then
          COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
        else
          COMPREPLY=($(compgen -W "ls create edit delete info invite" -- "${cur}"))
        fi
      elif [[ "${words[sub_idx]}" == "ls" ]]; then
        COMPREPLY=($(compgen -W "-h --help -v --verbose" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "create" ]]; then
        COMPREPLY=($(compgen -W "-h --help -g --include-groups -c --include-channels -b --include-bots -C --include-contacts -N --include-non-contacts --exclude-muted --exclude-read --exclude-archived -i --include-chats -p --pinned-chats -e --exclude-chats --icon --color --color-id --shareable --is-shareable" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "edit" ]]; then
        COMPREPLY=($(compgen -W "-h --help -t --title --icon --color --color-id --shareable --is-shareable --no-shareable -a --add-chat -r --remove-chat -P --pin-chat -U --unpin-chat --add-excluded-chat --remove-excluded-chat -i --include-chats -p --pinned-chats -e --exclude-chats -g --include-groups -c --include-channels -b --include-bots -C --include-contacts -N --include-non-contacts --exclude-muted --exclude-read --exclude-archived" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "delete" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "info" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "invite" ]]; then
        COMPREPLY=($(compgen -W "-h --help --create --delete --link -N --name -c --chats" -- "${cur}"))
      fi
      ;;
    search)
      if [[ ${cword} -eq ${sub_idx} ]]; then
        if [[ "${cur}" == -* ]]; then
          COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
        else
          COMPREPLY=($(compgen -W "chats supergroups channels msgs users files" -- "${cur}"))
        fi
      elif [[ "${words[sub_idx]}" == "chats" ]]; then
        COMPREPLY=($(compgen -W "-h --help -n --limit -o --offset -v --verbose" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "supergroups" ]]; then
        COMPREPLY=($(compgen -W "-h --help -n --limit -o --offset -v --verbose" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "channels" ]]; then
        COMPREPLY=($(compgen -W "-h --help -n --limit -o --offset -v --verbose" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "msgs" ]]; then
        COMPREPLY=($(compgen -W "-h --help -c --chat --topic -t --type -S --since -U --until --chat-list --chat-type -n --limit -o --offset -v --verbose" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "users" ]]; then
        COMPREPLY=($(compgen -W "-h --help -n --limit -o --offset -v --verbose" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "files" ]]; then
        COMPREPLY=($(compgen -W "-h --help -t --type -c --chat --topic -S --since -U --until --chat-list --chat-type -n --limit -o --offset -v --verbose" -- "${cur}"))
      fi
      ;;
    story)
      if [[ ${cword} -eq ${sub_idx} ]]; then
        if [[ "${cur}" == -* ]]; then
          COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
        else
          COMPREPLY=($(compgen -W "post edit info viewers pin unpin react privacy stealth ls delete" -- "${cur}"))
        fi
      elif [[ "${words[sub_idx]}" == "post" ]]; then
        COMPREPLY=($(compgen -W "-h --help -f --file -p --photo -v --video -c --caption --parse-mode --privacy --period --pinned --protect -l --link -r --reaction -C --chat" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "edit" ]]; then
        COMPREPLY=($(compgen -W "-h --help -s --story-id -p --photo -v --video -c --caption --parse-mode -l --link -r --reaction -C --chat" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "info" ]]; then
        COMPREPLY=($(compgen -W "-h --help -s --story-id -C --chat" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "viewers" ]]; then
        COMPREPLY=($(compgen -W "-h --help -s --story-id -n --limit -q --query" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "pin" ]]; then
        COMPREPLY=($(compgen -W "-h --help -s --story-id -C --chat" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "unpin" ]]; then
        COMPREPLY=($(compgen -W "-h --help -s --story-id -C --chat" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "react" ]]; then
        COMPREPLY=($(compgen -W "-h --help -s --story-id -e --emoji -C --chat" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "privacy" ]]; then
        COMPREPLY=($(compgen -W "-h --help -s --story-id --privacy" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "stealth" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "ls" ]]; then
        COMPREPLY=($(compgen -W "-h --help -C --chat -n --limit -p --pinned --posts -a --archived -A --all" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "delete" ]]; then
        COMPREPLY=($(compgen -W "-h --help -s --story-id -C --chat" -- "${cur}"))
      fi
      ;;
    status)
      if [[ ${cword} -eq ${sub_idx} ]]; then
        if [[ "${cur}" == -* ]]; then
          COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
        else
          COMPREPLY=($(compgen -W "ls set clear current" -- "${cur}"))
        fi
      elif [[ "${words[sub_idx]}" == "ls" ]]; then
        COMPREPLY=($(compgen -W "-h --help -f --filter -r --recent -p --packs" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "set" ]]; then
        COMPREPLY=($(compgen -W "-h --help -e --emoji -d --duration -C --chat" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "clear" ]]; then
        COMPREPLY=($(compgen -W "-h --help -C --chat" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "current" ]]; then
        COMPREPLY=($(compgen -W "-h --help -C --chat" -- "${cur}"))
      fi
      ;;
    completion)
      if [[ ${cword} -eq ${sub_idx} ]]; then
        if [[ "${cur}" == -* ]]; then
          COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
        else
          COMPREPLY=($(compgen -W "bash zsh fish" -- "${cur}"))
        fi
      elif [[ "${words[sub_idx]}" == "bash" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "zsh" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "fish" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      fi
      ;;
    *)
      ;;
  esac

  return 0
}

complete -F _grm_completions grm
