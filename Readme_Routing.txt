Routing Application Readme

Das ganze Projekt wurde auf Ubuntu 24.04 entwickelt und ebenfalls auf einer VM mit Ubuntu 20.04 getestet (Neben den Quelldateien und den Instruktionen wie diese kompiliert werden sind für den Notfall die Executeables der Polygongenerierung und von Dijkstra enthalten). Unten ist eine Auflistung aller enthaltenen Dateien sowie der Projektstruktur. Ich hoffe alle notwendigen Libraries und Packages sind korrekt aufgeführt und referenziert, da beide Betriebssysteme nicht komplett neu aufgesetzt wurden zum Testen.

Das Projekt basiert auf der Library Libosmium und alle im Abgabeordner enthaltenen Dateien wurden direkt in den Libosmium Ordner der Installation gelegt. Diese Library wurde wie folgt installiert:
git clone https://github.com/osmcode/libosmium.git
cd libosmium
mkdir build && cd build
cmake ..
sudo make install

Zum Kompilieren werden die folgenden Packages und Requirements benötigt:
- build-essential
- libprotobuf-dev
- libexpat1-dev
- zlib1g-dev
- libbz2-dev
- liblz4-dev
(sudo apt install libprotobuf-dev libexpat1-dev zlib1g-dev libbz2-dev liblz4-dev)

Der Befehl zum Kompilieren des Coastline Codes: 
g++ extract_polygons.cpp -std=c++17 -O3 -march=native -flto -I./include -I/usr/local/include -lprotobuf -lexpat -lz -lbz2 -llz4 -o extract_polygons

Der Befehl zum Kompilieren des Dijkstra-Codes: 
g++ dijkstra.cpp -O3 -o dijkstra

Zur Ausführung der Webapp wird crow als http Server verwendet. Dies kann über vcpkg installiert werden und benötigt im weiteren Verlauf lediglich den Pfad zur vcpkg Installation im run_app.sh Shellskript. Dort wird die Anwendung mit Hilfe von CMake gebaut und gestartet und ist über den Browser (localhost:18080) erreichbar. Screenshots sind angehängt.


Im Abgabeordner sind folgende Dateien enthalten:

- 10kBidirektional.fmi: Der Beispielgraph mit 10.000 Knoten der korrekt generiert wurde. Auf diesem Beispiel basierend wurde Dijkstra und die Routing GUI getestet.
- coastlines_antarctica.json: Der Output der Antarctica Datei von extract_polygons.cpp (zur Kontrolle mit GeoJSON dass die Rohdatenfilterung korrekt funktioniert)
- Dijkstra Executeable: Kompilierter Quellcode für die Dijkstra Implementierung, der von der Routing GUI Implementierung aufgerufen wird.
- Dijkstra.cpp: Quellcode der Dijkstra Implementierung
- extract_polygons Executeable: Kompilierter Quellcode der Coastline Extrahierung
- extract_polygons.cpp: Quellcode der Coastline Extrahierung basierend auf Libosmium
- Graph_example 1 und 2.jpeg: Beispielbilder der Graphgenerierung (leider nur im kleinen Stil)
- include ordner: darin enthalten sind die Headerfiles für osmium, die bei der Kompilierung benötigt werden
- osmium_utils.hpp: Includes für die Coastline Extrahierung
- Overview_Ordnerstruktur.png: Übersicht aller Dateien im Libosmium Ordner (noch zusätzliche Dateien aus Entwicklung abgebildet die nicht benötigt werden)
- requirements.txt: Aktuelle Übersicht aller installierten Packages auf Ubuntu. Nicht alle werden für dieses Projekt benötigt (Nummer sicher)
- routing_app Ordner: Alles notwendige für die GUI:
	- build/run_app.sh: Bash Skript zum Starten der Anwendung, ruft CMake auf und erstellt alle notwendigen Dateien im Build-Ordner. 
	Hier muss lediglich der Pfad zum Installationsort von vcpkg geändert werden. (vcpkg muss benutzt werden um Crow zu installieren, 
	das den HTTP Server für die GUI zur Verfügung stellt. Die GUI ist unter localhost:18080 erreichbar.)
	- Routing.cpp: Quellcode für den HTTP Server
	- Routing.hpp: Includes für den HTTP Server
	- static Ordner:
		- index.html: Das Grundgerüst für die Webapp
		- main.js: Logik für die Webapp
		- style.css: Stylesheet für die Webapp
- Routing_Route.png: Screenshot der Webapp nachdem Start und Zielknoten eingegeben wurden und der Button gedrückt wurde.
- Rounting_Startpage.png: Screenshot der Webapp direkt nach dem Start (ohne Eingabe)
- Run_Routing_app.png: Beispielaufruf zum Build und Execute der Routing Webapp
