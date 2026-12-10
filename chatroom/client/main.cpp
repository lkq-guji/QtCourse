#include "chatclient.h"
#include "../common/windowstyle.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    applyWindowStyle(app);
    ChatClient client;
    client.show();
    return app.exec();
}
