NETWORK_TOOL for sildenOS

Written in Wren. Change any file here in the editor and save: the program starts again with the change.

main.wren          the start: makes the window and a clock for it
Modules/App        the window: pages, keys, what goes on in the background
Modules/Core       bytes and addresses, drawing, settings and files
Modules/Network    finding devices and what they are (identify, inquirer, upnp, snmp), names, makers, when they were here,
                   watching the connection, the way out, speed
Modules/Security   the checks
Modules/Tools      tools.wren has the list; home, internet, report, ports: the bigger ones
Modules/Tabs       the pages, one file each
Lists              who makes what: from the IEEE's public list, by way of the package oui-data (vendors-LICENSE.txt)
Data               what it has saved: settings.txt, and a folder for each network. It stays when sildenOS is upgraded.
                   The folders are encrypted, with a key that only this PC has, and nothing of it is sent anywhere.
                   Only the list (E) and the report, which you ask for, are readable files, in /home/documents.

Before R is pressed it only asks for the router's hardware address, to know which network this is.
What it sends after that: ARP, ping and greetings to ports in your own network; pings to 1.1.1.1 and 8.8.8.8; name questions; the
speed test and the question for your public address go to speed.cloudflare.com. Change that in Data/settings.txt.
Once a day each device at home is asked what it is: greetings to 28 ports, its UPnP description, SNMP with the usual
password "public", and the front page of its web server. look=off stops that. It never logs in anywhere.
The security check also asks for the names dnssec-failed.org and 192.168.1.1.nip.io.
Only when you start the tool: Who owns it (rdap.org and Team Cymru's name servers get the address), What is seen of us
(internetdb.shodan.io gets it), Me or them, Game servers, Health check, and the two about name servers.
Only look at networks that are yours, or where you may.
