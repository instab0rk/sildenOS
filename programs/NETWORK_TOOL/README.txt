NETWORK_TOOL for SildenOS

Written in Wren. Change any file here in the editor and save: the program starts again with the change.

main.wren          the start: makes the window and a clock for it
Modules/App        the window: pages, keys, what goes on in the background
Modules/Core       bytes and addresses, drawing, settings and files
Modules/Network    finding devices, names, makers, watching the connection, the way out, speed
Modules/Security   the checks
Modules/Tools      port scan, ping, name lookup, web check, time, wake, calculator
Modules/Tabs       the pages, one file each
Lists              who makes what: from the IEEE's public list, by way of the package oui-data (vendors-LICENSE.txt)
Data               what it has saved: settings.txt, and a folder for each network. It stays when SildenOS is upgraded.

What it sends: ARP, ping and greetings to ports in your own network; pings to 1.1.1.1 and 8.8.8.8; name questions; the
speed test and the question for your public address go to speed.cloudflare.com. Change that in Data/settings.txt.
Only look at networks that are yours, or where you may.
