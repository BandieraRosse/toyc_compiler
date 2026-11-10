// Bundled sounds: success.mp3 = Man!; failed.mp3 = What can I say?
fn command_finished(code) {
    if code == 0 {
        play("success.mp3")
    } else {
        play("failed.mp3")
    }
}

print("Cscript sound shell: try true / false; type exit to leave")
shell(command_finished)
