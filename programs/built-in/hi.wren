// The smallest live program. Change the text, press Ctrl+S, then type: hi
import "silden" for Commands, Term, Color, Sys

Commands.add("hi", "say hello") {|args|
  Term.print(Color.ink(Color.ok) + "Hello" + Color.ink(Color.text) + " from %(Sys.snapshot), written in Wren and running inside the system.")
}
