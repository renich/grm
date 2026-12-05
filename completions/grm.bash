#!/usr/bin/bash
# Bash completion script for grm (Group & Telegram Manager CLI)
# Generated dynamically by introspection of CommandRegistry

_grm_completions() {
  local cur prev words cword
  _init_completion || return

  local global_opts="-h --help -H --help=all -V --version -v --verbose -d --debug -q --quiet -c --config --profile -T --test-dc --dry-run --daemon --no-daemon -F --format -p -P --pretty --fields -N --name-format -u --username --full-name --color --no-color"
  local commands="auth login logout config doctor daemon watch chat msg topic file folder community search member invite user session story status completion"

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
        COMPREPLY=($(compgen -W "-h --help --api-id --api-hash --profile --format --color --sender-name-format --force" -- "${cur}"))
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
    daemon)
      if [[ ${cword} -eq ${sub_idx} ]]; then
        if [[ "${cur}" == -* ]]; then
          COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
        else
          COMPREPLY=($(compgen -W "run start stop status systemd" -- "${cur}"))
        fi
      elif [[ "${words[sub_idx]}" == "run" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "start" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "stop" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "status" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "systemd" ]]; then
        COMPREPLY=($(compgen -W "-h --help --exec-path" -- "${cur}"))
      fi
      ;;
    watch)
      COMPREPLY=($(compgen -W "-h --help -c --chat -t --type --exec -n --limit --timeout" -- "${cur}"))
      ;;
    chat)
      if [[ ${cword} -eq ${sub_idx} ]]; then
        if [[ "${cur}" == -* ]]; then
          COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
        else
          COMPREPLY=($(compgen -W "ls create info set-title set-desc set-username set-photo get-photo rm-photo pin unpin delete leave archive unarchive mute unmute unread" -- "${cur}"))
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
      elif [[ "${words[sub_idx]}" == "set-username" ]]; then
        COMPREPLY=($(compgen -W "-h --help --clear" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "set-photo" ]]; then
        COMPREPLY=($(compgen -W "-h --help --animation --static --timestamp --previous --custom-emoji-id --sticker --bg-color --suggest --clear --delete" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "get-photo" ]]; then
        COMPREPLY=($(compgen -W "-h --help -o --output --small --big" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "rm-photo" ]]; then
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
          COMPREPLY=($(compgen -W "ls send forward info edit search export tail pin unpin delete react reactions scheduled read draft link" -- "${cur}"))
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
        COMPREPLY=($(compgen -W "-h --help -f --format -o --output -t --topic -n --limit -S --since -U --until -F --filter --sender --with-media -r --reverse" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "tail" ]]; then
        COMPREPLY=($(compgen -W "-h --help -c --chat -t --type --exec -n --limit --timeout" -- "${cur}"))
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
    community)
      if [[ ${cword} -eq ${sub_idx} ]]; then
        if [[ "${cur}" == -* ]]; then
          COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
        else
          COMPREPLY=($(compgen -W "ls info create set-name set-photo chats add-chat rm-chat requests approve deny delete" -- "${cur}"))
        fi
      elif [[ "${words[sub_idx]}" == "ls" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "info" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "create" ]]; then
        COMPREPLY=($(compgen -W "-h --help --chat --hidden" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "set-name" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "set-photo" ]]; then
        COMPREPLY=($(compgen -W "-h --help --animation --static --timestamp --custom-emoji-id --sticker --bg-color --clear --delete" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "chats" ]]; then
        COMPREPLY=($(compgen -W "-h --help --suitable --member" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "add-chat" ]]; then
        COMPREPLY=($(compgen -W "-h --help --hidden" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "rm-chat" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "requests" ]]; then
        COMPREPLY=($(compgen -W "-h --help --offset -n --limit" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "approve" ]]; then
        COMPREPLY=($(compgen -W "-h --help --all" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "deny" ]]; then
        COMPREPLY=($(compgen -W "-h --help --all" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "delete" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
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
        COMPREPLY=($(compgen -W "-h --help -t --type --stream -n --limit -o --offset -v --verbose" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "supergroups" ]]; then
        COMPREPLY=($(compgen -W "-h --help --stream -n --limit -o --offset -v --verbose" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "channels" ]]; then
        COMPREPLY=($(compgen -W "-h --help --stream -n --limit -o --offset -v --verbose" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "msgs" ]]; then
        COMPREPLY=($(compgen -W "-h --help -c --chat --topic -t --type -S --since -U --until --chat-list --chat-type --stream -n --limit -o --offset -v --verbose" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "users" ]]; then
        COMPREPLY=($(compgen -W "-h --help --stream -n --limit -o --offset -v --verbose" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "files" ]]; then
        COMPREPLY=($(compgen -W "-h --help -t --type -c --chat --topic -S --since -U --until --chat-list --chat-type --stream -n --limit -o --offset -v --verbose" -- "${cur}"))
      fi
      ;;
    member)
      if [[ ${cword} -eq ${sub_idx} ]]; then
        if [[ "${cur}" == -* ]]; then
          COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
        else
          COMPREPLY=($(compgen -W "ls info add ban unban kick promote restrict tag transfer-owner audit-log" -- "${cur}"))
        fi
      elif [[ "${words[sub_idx]}" == "ls" ]]; then
        COMPREPLY=($(compgen -W "-h --help -f --filter -q --query -t --topic -o --offset -n --limit" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "info" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "add" ]]; then
        COMPREPLY=($(compgen -W "-h --help -f --forward-limit" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "ban" ]]; then
        COMPREPLY=($(compgen -W "-h --help --until --revoke --no-revoke" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "unban" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "kick" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "promote" ]]; then
        COMPREPLY=($(compgen -W "-h --help --all --can-be-edited --no-can-be-edited --manage-chat --change-info --post-messages --edit-messages --delete-messages --invite-users --restrict-members --pin-messages --manage-topics --promote-members --manage-video-chats --post-stories --edit-stories --delete-stories --manage-direct-messages --manage-tags --send-welcome --anonymous" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "restrict" ]]; then
        COMPREPLY=($(compgen -W "-h --help --until --send-messages --send-audios --send-documents --send-photos --send-videos --send-video-notes --send-voice-notes --send-polls --send-other --add-previews --react --edit-tag --change-info --invite-users --pin-messages --create-topics" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "tag" ]]; then
        COMPREPLY=($(compgen -W "-h --help --clear" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "transfer-owner" ]]; then
        COMPREPLY=($(compgen -W "-h --help --password-file --password-stdin" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "audit-log" ]]; then
        COMPREPLY=($(compgen -W "-h --help -q --query -f --filter -u --user --from-event -n --limit" -- "${cur}"))
      fi
      ;;
    invite)
      if [[ ${cword} -eq ${sub_idx} ]]; then
        if [[ "${cur}" == -* ]]; then
          COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
        else
          COMPREPLY=($(compgen -W "ls create edit revoke check join requests approve deny" -- "${cur}"))
        fi
      elif [[ "${words[sub_idx]}" == "ls" ]]; then
        COMPREPLY=($(compgen -W "-h --help --revoked --creator -n --limit" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "create" ]]; then
        COMPREPLY=($(compgen -W "-h --help --name --expire --limit --request" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "edit" ]]; then
        COMPREPLY=($(compgen -W "-h --help --name --expire --limit --request --no-request" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "revoke" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "check" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "join" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "requests" ]]; then
        COMPREPLY=($(compgen -W "-h --help -l --link -q --query -n --limit" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "approve" ]]; then
        COMPREPLY=($(compgen -W "-h --help --all -l --link" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "deny" ]]; then
        COMPREPLY=($(compgen -W "-h --help --all -l --link" -- "${cur}"))
      fi
      ;;
    user)
      if [[ ${cword} -eq ${sub_idx} ]]; then
        if [[ "${cur}" == -* ]]; then
          COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
        else
          COMPREPLY=($(compgen -W "contacts add-contact rm-contact import-contacts info photos set-photo rm-photo block unblock blocked saved-tags saved-tag-label saved-search" -- "${cur}"))
        fi
      elif [[ "${words[sub_idx]}" == "contacts" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "add-contact" ]]; then
        COMPREPLY=($(compgen -W "-h --help --phone --first-name --last-name --note --share-phone" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "rm-contact" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "import-contacts" ]]; then
        COMPREPLY=($(compgen -W "-h --help -f --file --format" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "info" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "photos" ]]; then
        COMPREPLY=($(compgen -W "-h --help -o --offset -n --limit" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "set-photo" ]]; then
        COMPREPLY=($(compgen -W "-h --help --user --bot --public --suggest --animation --static --timestamp --previous --custom-emoji-id --sticker --bg-color --clear --delete" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "rm-photo" ]]; then
        COMPREPLY=($(compgen -W "-h --help --current --public --user --bot" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "block" ]]; then
        COMPREPLY=($(compgen -W "-h --help --stories" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "unblock" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "blocked" ]]; then
        COMPREPLY=($(compgen -W "-h --help --stories -o --offset -n --limit" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "saved-tags" ]]; then
        COMPREPLY=($(compgen -W "-h --help -t --topic" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "saved-tag-label" ]]; then
        COMPREPLY=($(compgen -W "-h --help --custom-emoji-id --clear" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "saved-search" ]]; then
        COMPREPLY=($(compgen -W "-h --help -t --topic --tag --custom-emoji-id -q --query --from-message -o --offset -n --limit" -- "${cur}"))
      fi
      ;;
    session)
      if [[ ${cword} -eq ${sub_idx} ]]; then
        if [[ "${cur}" == -* ]]; then
          COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
        else
          COMPREPLY=($(compgen -W "ls terminate terminate-others" -- "${cur}"))
        fi
      elif [[ "${words[sub_idx]}" == "ls" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "terminate" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
      elif [[ "${words[sub_idx]}" == "terminate-others" ]]; then
        COMPREPLY=($(compgen -W "-h --help" -- "${cur}"))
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
