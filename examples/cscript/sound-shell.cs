// Put success.mp3 and failed.mp3 beside this script.
fn command_finished(code) {
    if code == 0 {
        play("success.mp3")
    } else {
        play("failed.mp3")
    }
}

print("Cscript sound shell: try true / false; type exit to leave")
shell(command_finished)
