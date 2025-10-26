**- Networked Wordle -**

A multithreaded TCP Wordle clone written in C.

This implements both a *Wordle Server* that handles multiple clients concurrently and a *Client* that connects to play interactively.



**\*\* TO RUN \*\***

*Starting the server*

./wordle\_server <port> <seed> dict.txt <num\_words>

port - port number for incoming connections

seed - random seed for word selection

dict.txt - dictionary file of 5-letter words

num\_words - number of words to load from the dictionary



*Client joins*

./wordle\_client

