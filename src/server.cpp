#include "server.hpp"
#include "httplib.hpp"
#include "nlohmann/json.hpp"
#include "udsf.hpp"

#include <optional>

namespace {

enum Etag_Compare_Status { EQUAL, NOT_EQUAL, NONE };

Etag_Compare_Status checkIfMatch(const httplib::Request &req,
                                 std::string etag) {
    if (!req.has_header("If-Match")) {
        return NONE;
    }
    if (req.get_header_value("If-Match") == etag) {
        return EQUAL;
    }
    return NOT_EQUAL;
}

Etag_Compare_Status checkIfNoneMatch(const httplib::Request &req,
                                     std::string etag) {
    if (!req.has_header("If-None-Match")) {
        return NONE;
    }
    if (req.get_header_value("If-None-Match") == etag) {
        return NOT_EQUAL;
    }
    return EQUAL;
}

void getRecordHandler(const httplib::Request &req, httplib::Response &res,
                      UDSF &udsf) {
    std::cout << "getRecord\n";
    auto record = udsf.getRecord(RecordPath(req.path_params.at("realmId"),
                                            req.path_params.at("storageId"),
                                            req.path_params.at("recordId")));
    if (record == std::nullopt) {
        res.status = 404;
    } else {
        std::string answer = record->toJsonString();
        std::string hash = std::to_string(std::hash<std::string>{}(answer));
        res.set_header("ETag", hash);

        auto etag_status = checkIfNoneMatch(req, hash);

        if (etag_status == EQUAL) {
            res.status = 304;
        } else {
            res.status = 200;
            res.set_content(answer, "application/json");
        }
    }
}

void createOrModifyRecordHandler(const httplib::Request &req,
                                 httplib::Response &res, UDSF &udsf) {
    std::cout << "createOrModifyRecord\n";
    Status status = DEFAULT;
    if (req.body == "") {
        res.status = 400;
        return;
    }
    std::string hash = udsf.getRecordHash(RecordPath(
        req.path_params.at("realmId"), req.path_params.at("storageId"),
        req.path_params.at("recordId")));

    auto etag_status = checkIfMatch(req, hash);
    auto etag_status_none = checkIfNoneMatch(req, hash);

    if (etag_status != NONE && etag_status_none != NONE) {
        res.status = 400;
        return;
    }
    if (etag_status == NOT_EQUAL || etag_status_none == EQUAL) {
        res.status = 412;
        res.set_header("ETag", hash);
        return;
    }
    if (((req.get_header_value("If-None-Match") == "*") && hash != "") ||
        ((req.get_header_value("If-None-Match") != "*") &&
         (req.get_header_value("If-None-Match") != "") && hash == "")) {
        res.status = 412;
        res.set_header("ETag", hash);
        return;
    }

    udsf.createOrModifyRecord(RecordPath(req.path_params.at("realmId"),
                                         req.path_params.at("storageId"),
                                         req.path_params.at("recordId")),
                              req.body, status);
    hash = udsf.getRecordHash(RecordPath(req.path_params.at("realmId"),
                                         req.path_params.at("storageId"),
                                         req.path_params.at("recordId")));
    res.set_header("ETag", hash);
    if (status == CREATED) {
        res.status = 201;
    } else if (status == MODIFIED) {
        res.status = 204;
    }
}

void deleteRecordHandler(const httplib::Request &req, httplib::Response &res,
                         UDSF &udsf) {
    std::cout << "deleteRecord\n";
    Status status = DEFAULT;

    std::string hash = udsf.getRecordHash(RecordPath(
        req.path_params.at("realmId"), req.path_params.at("storageId"),
        req.path_params.at("recordId")));

    auto etag_status = checkIfMatch(req, hash);

    if (etag_status == NOT_EQUAL && hash != "") {
        res.status = 412;
        res.set_header("ETag", hash);
        return;
    }

    udsf.deleteRecord(RecordPath(req.path_params.at("realmId"),
                                 req.path_params.at("storageId"),
                                 req.path_params.at("recordId")),
                      status);
    if (status == NOT_FOUND) {
        res.status = 404;
    } else if (status == DELETED) {
        res.set_header("ETag", hash);  // ??? Запись удалена
        res.status = 204;
    }
}

void getBlockListHandler(const httplib::Request &req, httplib::Response &res,
                         UDSF &udsf) {
    std::cout << "getBlockList\n";
    std::optional<Record> record = udsf.getBlockList(RecordPath(
        req.path_params.at("realmId"), req.path_params.at("storageId"),
        req.path_params.at("recordId")));

    std::string hash = udsf.getRecordNoMetaHash(RecordPath(
        req.path_params.at("realmId"), req.path_params.at("storageId"),
        req.path_params.at("recordId")));

    if (record == std::nullopt) {
        res.status = 404;
    } else {
        res.status = 200;
        res.set_header("ETag", hash);
        res.set_content((*record).toJsonStringNoMeta(), "application/json");
    }
}

void getBlockHandler(const httplib::Request &req, httplib::Response &res,
                     UDSF &udsf) {
    std::cout << "getBlock\n";
    auto block = udsf.getBlock(RecordPath(req.path_params.at("realmId"),
                                          req.path_params.at("storageId"),
                                          req.path_params.at("recordId")),
                               req.path_params.at("blockId"));
    if (!block) {
        res.status = 404;
    } else {
        std::string content = (*block)["content"];
        std::string hash = std::to_string(std::hash<std::string>{}(content));
        std::string content_type = (*block)["Content-Type"];
        res.status = 200;
        res.set_header("ETag", hash);
        res.set_content(content, content_type);
    }
}

void createOrModifyBlockHandler(const httplib::Request &req,
                                httplib::Response &res, UDSF &udsf) {
    std::cout << "createOrModifyBlock\n";
    Status status = DEFAULT;
    if (req.body == "") {
        res.status = 400;
        return;
    }

    std::string hash =
        udsf.getBlockHash(RecordPath(req.path_params.at("realmId"),
                                     req.path_params.at("storageId"),
                                     req.path_params.at("recordId")),
                          req.path_params.at("blockId"));

    auto etag_status = checkIfMatch(req, hash);
    auto etag_status_none = checkIfNoneMatch(req, hash);

    if (etag_status != NONE && etag_status_none != NONE) {
        res.status = 400;
        return;
    }
    if (etag_status == NOT_EQUAL || etag_status_none == EQUAL) {
        res.status = 412;
        res.set_header("ETag", hash);
        return;
    }
    if (((req.get_header_value("If-None-Match") == "*") && hash != "") ||
        ((req.get_header_value("If-None-Match") != "*") &&
         (req.get_header_value("If-None-Match") != "") && hash == "")) {
        res.status = 412;
        res.set_header("ETag", hash);
        return;
    }

    udsf.createOrModifyBlock(RecordPath(req.path_params.at("realmId"),
                                        req.path_params.at("storageId"),
                                        req.path_params.at("recordId")),
                             req.path_params.at("blockId"), req.body,
                             req.get_header_value("Content-Type"), status);
    hash = udsf.getBlockHash(RecordPath(req.path_params.at("realmId"),
                                        req.path_params.at("storageId"),
                                        req.path_params.at("recordId")),
                             req.path_params.at("blockId"));
    if (status == CREATED) {
        res.set_header("ETag", hash);
        res.status = 201;
    } else if (status == MODIFIED) {
        res.set_header("ETag", hash);
        res.status = 204;
    } else if (status == NOT_FOUND) {
        res.status = 404;
    }
}

void deleteBlockHandler(const httplib::Request &req, httplib::Response &res,
                        UDSF &udsf) {
    std::cout << "deleteBlock\n";
    Status status = DEFAULT;

    std::string hash =
        udsf.getBlockHash(RecordPath(req.path_params.at("realmId"),
                                     req.path_params.at("storageId"),
                                     req.path_params.at("recordId")),
                          req.path_params.at("blockId"));

    auto etag_status = checkIfMatch(req, hash);

    if (etag_status == NOT_EQUAL && hash != "") {
        res.status = 412;
        res.set_header("ETag", hash);
        return;
    }
    udsf.deleteBlock(RecordPath(req.path_params.at("realmId"),
                                req.path_params.at("storageId"),
                                req.path_params.at("recordId")),
                     req.path_params.at("blockId"), status);
    if (status == DELETED) {
        res.set_header("ETag", hash);  // ??? Блок удален
        res.status = 201;
    } else if (status == NOT_FOUND) {
        res.status = 404;
    }
}

};  // namespace

void UDSFServer::run(std::string host, unsigned int port,
                     std::string file_path) {
    server.set_exception_handler([](const httplib::Request &req,
                                    httplib::Response &res,
                                    std::exception_ptr ep) {
        try {
            std::rethrow_exception(ep);
        } catch (const std::exception &e) {
            res.status = 500;
            res.set_content(std::string("Error: ") + e.what(), "text/plain");
        }
    });
    udsf.load(file_path);
    registerHandlers(server, udsf);
    server.listen(host, port);
    udsf.save(file_path);
}

void UDSFServer::registerHandlers(httplib::Server &server, UDSF &udsf) {
    server.Get("/nudsf-dr/v1/:realmId/:storageId/records/:recordId",
               [&udsf](const httplib::Request &req, httplib::Response &res) {
                   getRecordHandler(req, res, udsf);
               });  // getRecord

    server.Put("/nudsf-dr/v1/:realmId/:storageId/records/:recordId",
               [&udsf](const httplib::Request &req, httplib::Response &res) {
                   createOrModifyRecordHandler(req, res, udsf);
               });  // createOrModifyRecord

    server.Delete("/nudsf-dr/v1/:realmId/:storageId/records/:recordId",
                  [&udsf](const httplib::Request &req, httplib::Response &res) {
                      deleteRecordHandler(req, res, udsf);
                  });  // deleteRecord

    server.Get("/nudsf-dr/v1/:realmId/:storageId/records/:recordId/blocks",
               [&udsf](const httplib::Request &req, httplib::Response &res) {
                   getBlockListHandler(req, res, udsf);
               });  // getBlockList

    server.Get(
        "/nudsf-dr/v1/:realmId/:storageId/records/:recordId/blocks/:blockId",
        [&udsf](const httplib::Request &req, httplib::Response &res) {
            getBlockHandler(req, res, udsf);
        });  // getBlock

    server.Put(
        "/nudsf-dr/v1/:realmId/:storageId/records/:recordId/blocks/:blockId",
        [&udsf](const httplib::Request &req, httplib::Response &res) {
            createOrModifyBlockHandler(req, res, udsf);
        });  // createOrModifyBlock

    server.Delete(
        "/nudsf-dr/v1/:realmId/:storageId/records/:recordId/blocks/:blockId",
        [&udsf](const httplib::Request &req, httplib::Response &res) {
            deleteBlockHandler(req, res, udsf);
        });  // deleteBlock
}
