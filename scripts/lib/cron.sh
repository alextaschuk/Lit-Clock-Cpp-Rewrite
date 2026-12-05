#!/bin/bash
##################################################
# Configure and install a cron job for 
# auto-updates.
##################################################


##################################################
# Configure and create a cron job that is ran once
# every day at 04:00.
#
# Should be called in install_clock.sh.
##################################################
create_clock_cron_job() {
    echo ""
    echo "Enabling auto-updates for the clock..."

    # Add the update script to the user's cron table
    LOG_FILE="$SCRIPTS_DIR/update_clock.log"
    CRON_JOB="0 4 * * * bash \"$UPDATE_SCRIPT\" >> \"$LOG_FILE\" 2>&1"
    CURRENT_CRONTAB="$(crontab -l 2>/dev/null || true)"

    touch "$LOG_FILE"

    if printf '%s\n' "$CURRENT_CRONTAB" | grep -Fq "$UPDATE_SCRIPT"; then
        echo "Auto-update cron job already exists."
    else
        printf '%s\n%s\n' "$CURRENT_CRONTAB" "$CRON_JOB" | crontab -
        echo "The clock's auto-update script has been configured to run daily at 4:00 A.M."
        echo "  -Logs are stored at $LOG_FILE."
    fi
}


##################################################
# Let the user run `shutdown -r now` with sudo
# and without a password, so that the update
# script (which cron runs as the user) can restart
# the Pi. Only that exact command is allowed.
#
# Should be called in install_clock.sh.
##################################################
allow_passwordless_reboot() {
    echo ""
    echo "Configuring passwordless sudo to allow the auto-update script to restart the RPi..."

    local shutdown_cmd
    if ! shutdown_cmd="$(shutdown_path)"; then
        warn 0 "shutdown was not found, so the auto-update script won't be able to restart the RPi."
        return 0
    fi

    local rule
    rule="$(id -un) ALL=(root) NOPASSWD: $shutdown_cmd -r now"

    local staged="$REBOOT_SUDOERS_FILE.new"
    printf '%s\n' "$rule" | sudo tee "$staged" >/dev/null
    sudo chown root:root "$staged"
    sudo chmod 440 "$staged"

    if ! sudo visudo -c -q -f "$staged"; then
        sudo rm -f "$staged"
        warn 0 "visudo rejected the rule ($rule), so the auto-update script won't be able to restart the RPi."
        return 0
    fi

    sudo mv -f "$staged" "$REBOOT_SUDOERS_FILE"
    echo "Passwordless sudo for RPi restart is enabled. The auto-update script can now restart the RPi. Rule: $REBOOT_SUDOERS_FILE"
}


##################################################
# Remove the rule that lets the user restart the
# RPi without a password.
#
# /etc/sudoers.d usually can't be read by the
# user, so the file is removed with sudo without
# checking whether it exists first.
#
# Should be called in uninstall_clock.sh.
##################################################
remove_passwordless_reboot() {
    echo ""
    echo "Removing the auto-update script's permission to restart the RPi..."
    sudo rm -f "$REBOOT_SUDOERS_FILE" "$REBOOT_SUDOERS_FILE.new"
    echo "Removed $REBOOT_SUDOERS_FILE."
}


##################################################
# Remove the auto-update cron job from the user's
# cron table.
#
# Should be called in uninstall_clock.sh.
##################################################
remove_clock_cron_job() {
    echo ""
    echo "Removing the clock's auto-update cron job..."

    local current_crontab
    local new_crontab
    current_crontab="$(crontab -l 2>/dev/null || true)"

    if ! printf '%s\n' "$current_crontab" | grep -Fq "$UPDATE_SCRIPT"; then
        warn 1 "Auto-update cron job not found. Moving on..."
        return 0
    fi

    new_crontab="$(printf '%s\n' "$current_crontab" | grep -Fv "$UPDATE_SCRIPT" || true)"

    if printf '%s' "$new_crontab" | grep -q '[^[:space:]]'; then
        printf '%s\n' "$new_crontab" | crontab -
    else
        crontab -r # auto-update was the only job, so remove the (now empty) cron table
    fi

    echo "Auto-update cron job removed."
}
